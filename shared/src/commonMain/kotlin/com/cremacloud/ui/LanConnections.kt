package com.cremacloud.ui

import com.cremacloud.core.tr

import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.VerifiedPeer
import com.cremacloud.core.DockProbePhase
import com.cremacloud.core.DockProbeStatus
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.Deferred
import kotlinx.coroutines.async
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull

/** App-wide LAN operations. Screens supply a device, not a second probe implementation. */
internal class LanConnectionActions(
    val connect: (String) -> Unit,
    val connectFound: (DiscoveredServer) -> Unit,
    val discover: () -> Unit,
    val cancelDiscovery: () -> Unit,
    val toggleServer: () -> Unit,
    val disconnect: (String) -> Unit,
    val probeMany: (List<LanBranch>) -> Unit,
    val cancelProbes: () -> Unit
)

internal data class LanCheck(
    val running: Boolean = false,
    val result: DockDeviceTestResult? = null,
    val remoteAtStart: DockProbeStatus? = null
) {
    val quality: LinkQuality get() = when (result) {
        is DockDeviceTestResult.Measured -> result.quality
        DockDeviceTestResult.NoResponse, DockDeviceTestResult.TimedOut -> LinkQuality.FAILED
        else -> LinkQuality.UNKNOWN
    }
    val label: String get() = when {
        running -> tr("ui_consultando_91b0cbe1")
        result is DockDeviceTestResult.Measured -> listOfNotNull(quality.label, result.latencyMs?.let { it.toString() + " ms" }).joinToString(" · ")
        result == DockDeviceTestResult.TimedOut -> tr("ui_tiempo_agotado_579cb61b")
        result == DockDeviceTestResult.NoResponse -> tr("ui_sin_respuesta_a54b21ac")
        result == DockDeviceTestResult.Unavailable -> tr("ui_no_se_pudo_medir_e0bde1de")
        else -> tr("ui_sin_medir_4c58d8f9")
    }
}

/** Transient lost responses must not dismiss consent; an explicit close or a definite
 * unverified reply is authoritative. State is reset per connection revision. */
internal class HeartbeatGrace {
    private var revision=Long.MIN_VALUE
    private var misses=0
    fun terminal(session:Long, verified:Boolean?, closed:Boolean):Boolean {
        if(session!=revision){revision=session;misses=0}
        if(closed||verified==false){misses=0;return true}
        if(verified==true){misses=0;return false}
        misses=(misses+1).coerceAtMost(4)
        return misses>=4
    }
}

internal fun presentLanCheck(local: LanCheck?, wire: DockProbeStatus?,live:Long?=null): LanCheck =
    if (local?.running == true) local
    else if(wire?.phase!=DockProbePhase.RUNNING && live!=null && live in 0L..60_000L)
        LanCheck(result=dockDeviceTestResult(listOf(LanProbeResult.Measured(live))))
    else if (wire != null && (local?.result == null || wire != local.remoteAtStart))
        LanCheck(wire.phase == DockProbePhase.RUNNING, wire.toTestResult())
    else local ?: LanCheck()

internal data class LanConnectionSnapshot(
    val linked: List<LanBranch> = emptyList(),
    val found: List<DiscoveredServer> = emptyList(),
    val searchOpen: Boolean = false,
    val checks: Map<String, LanCheck> = emptyMap()
) {
    val dockDevices: List<DockDevice> get() = linked.mapNotNull { branch ->
        val target = branch.probeTarget ?: return@mapNotNull null
        val status = checks[branch.key] ?: LanCheck()
        DockDevice(target, branch.name, usb = false, active = true, type = branch.type,
            testable = true, lastTest = status.result, remoteTesting = status.running, sharedLan = true,
            verifiedSince=branch.verifiedSince,liveLatencyMs=branch.liveLatencyMs,recentOperations=branch.recentOperations)
    }
}

/** Owned by the view model, so changing tabs or closing the notch never cancels a probe. */
internal class LanCheckCoordinator(private val scope: CoroutineScope) {
    private val gate = Mutex()
    private val jobs = mutableMapOf<String, Deferred<DockDeviceTestResult>>()
    private val _checks = MutableStateFlow<Map<String, LanCheck>>(emptyMap())
    val checks = _checks.asStateFlow()

    suspend fun retain(keys: Set<String>) {
        gate.withLock {
            jobs.keys.toList().filterNot { it in keys }.forEach { jobs.remove(it)?.cancel() }
            _checks.update { it.filterKeys { key -> key in keys } }
        }
    }

    suspend fun cancel() = gate.withLock {
        val running = jobs.keys.toSet()
        jobs.values.forEach { it.cancel() }
        jobs.clear()
        _checks.update { it.filterKeys { key -> key !in running } }
    }

    suspend fun request(key: String, remote: DockProbeStatus?, isLive: () -> Boolean,
        measure: suspend () -> DockDeviceTestResult): DockDeviceTestResult {
        val task = gate.withLock {
            if (!isLive()) return DockDeviceTestResult.Unavailable
            jobs[key]?.takeIf { it.isActive } ?: scope.async(start = CoroutineStart.LAZY) {
                val self = coroutineContext[kotlinx.coroutines.Job]
                var result: DockDeviceTestResult? = null
                try {
                    val measured = try { withTimeoutOrNull(16_000) { measure() } ?: DockDeviceTestResult.TimedOut }
                    catch (cancelled: CancellationException) { throw cancelled }
                    catch (_: Exception) { DockDeviceTestResult.Unavailable }
                    result = measured.takeIf { isLive() }
                    result ?: DockDeviceTestResult.Unavailable
                } finally {
                    kotlinx.coroutines.withContext(kotlinx.coroutines.NonCancellable) {
                        gate.withLock {
                            if (jobs[key] == self) {
                                jobs.remove(key)
                                val latest = result
                                _checks.update {
                                    if (latest != null && isLive()) it + (key to LanCheck(result = latest, remoteAtStart = remote))
                                    else it - key
                                }
                            }
                        }
                    }
                }
            }.also {
                jobs[key] = it
                _checks.update { rows -> rows + (key to LanCheck(running = true, remoteAtStart = remote)) }
                it.start()
            }
        }
        return try { task.await() }
        catch (cancelled: CancellationException) {
            kotlinx.coroutines.currentCoroutineContext().ensureActive()
            DockDeviceTestResult.Unavailable
        }
    }
}


internal data class DockClosurePlan(val outgoing: String?, val incoming: List<VerifiedPeer>)

internal fun planDockClosure(
    client: ClientUiState, peers: List<VerifiedPeer>, usb: Boolean, onlyAddress: String? = null
): DockClosurePlan {
    val direct = client.targetAddress.trim().takeIf {
        it.isNotBlank() && (client.canTransferFiles || client.isConnectionVerified) &&
            isUsbConnectionTarget(it) == usb
    }
    fun sameRemote(peer: VerifiedPeer) = peer.peerDeviceType == client.remoteDeviceType &&
        peer.peerDeviceType.displayName(peer.peerName) == client.verifiedServerLabel && 
        (usb || endpointHost(peer.peerIp) == endpointHost(client.targetAddress))
    val incoming = peers.filter { it.isReady && isUsbConnectionTarget(it.peerIp) == usb }
    val selectDirect = direct != null && (onlyAddress == null || onlyAddress == direct ||
        incoming.any { it.peerIp == onlyAddress && sameRemote(it) })
    return DockClosurePlan(direct.takeIf { selectDirect }, incoming.filter {
        onlyAddress == null || it.peerIp == onlyAddress || (selectDirect && sameRemote(it))
    })
}
