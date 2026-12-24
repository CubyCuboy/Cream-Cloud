package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import com.cremacloud.ui.FeedbackMaterialOutlinedButton as OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import com.cremacloud.ui.FeedbackMaterialTextButton as TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DockProbeStatus
import com.cremacloud.core.DockProbePhase
import com.cremacloud.core.VerifiedPeer
import kotlin.time.TimeSource
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

sealed interface DockDeviceTestResult {
    data object Unavailable : DockDeviceTestResult
    data object NoResponse : DockDeviceTestResult
    data object TimedOut : DockDeviceTestResult
    data class Measured(val quality: LinkQuality, val latencyMs: Long?) : DockDeviceTestResult
}

internal fun dockDeviceTestResult(samples: List<LanProbeResult>): DockDeviceTestResult =
    when (val quality = classifyLan(samples)) {
        LinkQuality.UNKNOWN -> DockDeviceTestResult.Unavailable
        LinkQuality.FAILED -> DockDeviceTestResult.NoResponse
        else -> DockDeviceTestResult.Measured(quality, samples.filterIsInstance<LanProbeResult.Measured>()
            .map { it.milliseconds }.sorted().let { times -> times.getOrNull(times.size / 2) })
    }

internal fun DockDeviceTestResult.toDockProbe(): DockProbeStatus = when (this) {
    is DockDeviceTestResult.Measured -> DockProbeStatus(
        if (quality == LinkQuality.STABLE) DockProbePhase.STABLE else DockProbePhase.WEAK, latencyMs)
    DockDeviceTestResult.NoResponse -> DockProbeStatus(DockProbePhase.FAILED)
    DockDeviceTestResult.TimedOut -> DockProbeStatus(DockProbePhase.TIMED_OUT)
    DockDeviceTestResult.Unavailable -> DockProbeStatus(DockProbePhase.UNAVAILABLE)
}

internal fun DockProbeStatus.toTestResult(): DockDeviceTestResult? = when (phase) {
    DockProbePhase.STABLE -> DockDeviceTestResult.Measured(LinkQuality.STABLE, latencyMs)
    DockProbePhase.WEAK -> DockDeviceTestResult.Measured(LinkQuality.WEAK, latencyMs)
    DockProbePhase.FAILED -> DockDeviceTestResult.NoResponse
    DockProbePhase.TIMED_OUT -> DockDeviceTestResult.TimedOut
    DockProbePhase.UNAVAILABLE -> DockDeviceTestResult.Unavailable
    DockProbePhase.RUNNING -> null
}

/** One row per verified endpoint identity, never the local device over a loopback alias. */
internal fun workspaceDockDevices(
    localType: DeviceType, localNames: Set<String>, client: ClientUiState,
    peers: List<VerifiedPeer>, usbAvailable: Boolean, lastUsbTest: DockDeviceTestResult?
): List<DockDevice> {
    fun normalized(name: String) = name.trim().lowercase()
    fun other(type: DeviceType, name: String, usb: Boolean): Boolean {
        if (type == localType && localNames.any { normalized(it) == normalized(name) }) return false
        if (!usb) return true
        return usbAvailable && if (localType.isAndroid) type == DeviceType.WINDOWS_CEMU else type.isAndroid
    }
    val devices = buildList {
        val type = client.remoteDeviceType
        val label = client.remoteDeviceName ?: client.verifiedServerLabel
        val usb = isUsbConnectionTarget(client.targetAddress)
        if ((client.canTransferFiles || client.isConnectionVerified) && type != null && !label.isNullOrBlank() &&
            client.targetAddress.isNotBlank() && other(type, label, usb)) {
            add(DockDevice(client.targetAddress.trim(), type.displayName(label), usb, true, type = type,
                testable = client.canTransferFiles, lastTest = client.dockProbe?.toTestResult() ?: lastUsbTest.takeIf { usb },
                remoteTesting = client.dockProbe?.phase == DockProbePhase.RUNNING,verifiedSince=client.verifiedSince,liveLatencyMs=client.liveLatencyMs,recentOperations=client.peerRecentActivity))
        }
        peers.forEach { peer ->
            val cable = isUsbConnectionTarget(peer.peerIp)
            if (peer.isReady && other(peer.peerDeviceType, peer.peerName, cable))
                add(DockDevice(peer.peerIp, peer.peerDeviceType.displayName(peer.peerName), cable, isEmpty(),
                    type = peer.peerDeviceType, testable = true, lastTest = peer.dockProbe?.toTestResult(),
                    remoteTesting = peer.dockProbe?.phase == DockProbePhase.RUNNING,verifiedSince=peer.verifiedAt,liveLatencyMs=peer.liveLatencyMs))
        }
    }
    val rows = linkedMapOf<Any, DockDevice>()
    devices.forEach { next ->
        val key = if (next.usb) next.type to normalized(next.name) else next.address
        val previous = rows[key]
        rows[key] = if (previous == null) next else previous.copy(
            remoteTesting = previous.remoteTesting || next.remoteTesting,
            lastTest = next.lastTest ?: previous.lastTest,verifiedSince=previous.verifiedSince?:next.verifiedSince,
            liveLatencyMs=next.liveLatencyMs?:previous.liveLatencyMs,recentOperations=previous.recentOperations.ifEmpty{next.recentOperations}
        )
    }
    return rows.values.toList()
}

internal const val DockTestDisplayMs = 1500L

internal class DockDeviceTests {
    var active by mutableStateOf<String?>(null)
    var job: Job? = null
    val results = mutableStateMapOf<String, DockDeviceTestResult>()
    lateinit var launch: (List<DockDevice>) -> Unit
}

@Composable
internal fun rememberDockDeviceTests(
    devices: List<DockDevice>, simulated: Boolean, onTest: suspend (DockDevice) -> DockDeviceTestResult
): DockDeviceTests {
    val scope = rememberCoroutineScope()
    val liveDevices by rememberUpdatedState(devices)
    val test by rememberUpdatedState(onTest)
    val controller = remember(simulated) { DockDeviceTests() }
    val sharedResults = remember(simulated) { mutableMapOf<String, DockDeviceTestResult?>() }
    LaunchedEffect(devices.map { it.address to it.lastTest }) {
        sharedResults.keys.retainAll(devices.map { it.address }.toSet())
        devices.forEach { device ->
            val previous = sharedResults.put(device.address, device.lastTest)
            if (device.lastTest != null && previous != device.lastTest) controller.results.remove(device.address)
        }
    }
    LaunchedEffect(devices.map { it.address }) {
        val current = devices.map { it.address }.toSet()
        controller.results.keys.toList().filterNot(current::contains).forEach(controller.results::remove)
        if (controller.active != null && controller.active !in current) controller.job?.cancel()
    }
    controller.launch = { targets ->
        if (controller.job?.isActive != true && targets.isNotEmpty()) controller.job = scope.launch {
            try {
                for (device in targets) {
                    if (liveDevices.none { it.address == device.address && it.testable }) continue
                    controller.active = device.address
                    controller.results.remove(device.address)
                    val started = TimeSource.Monotonic.markNow()
                    val reply = if (simulated) DockDeviceTestResult.Measured(
                        if ((device.signalBars ?: 4) >= 3) LinkQuality.STABLE else LinkQuality.WEAK, null
                    ) else test(device)
                    delay((DockTestDisplayMs - started.elapsedNow().inWholeMilliseconds).coerceAtLeast(0L))
                    if (liveDevices.any { it.address == device.address }) controller.results[device.address] = reply
                }
            } finally { controller.active = null }
        }
    }
    return controller
}

@Composable
internal fun DockDeviceCards(
    devices: List<DockDevice>, localType: DeviceType?, simulated: Boolean, detailed: Boolean,
    controller: DockDeviceTests, onCloseDevice: ((DockDevice) -> Unit)?, onCancelLan: (() -> Unit)?
) {
    val scheme = MaterialTheme.colorScheme
    val active = controller.active

    Surface(
        Modifier.fillMaxWidth().padding(horizontal = 9.dp, vertical = 4.dp),
        shape = materialShape(RoundedCornerShape(14.dp)),
        color = scheme.surface.copy(alpha = .96f),
        contentColor = scheme.onSurface,
        border = BorderStroke(1.dp, scheme.outlineVariant)
    ) {
        Column(Modifier.padding(8.dp), verticalArrangement = Arrangement.spacedBy(7.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                Column(Modifier.weight(1f)) {
                    Text(tr("ui_equipos_6cdcea47"), style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold)
                    if (detailed) Text(if (simulated) tr("ui_pruebas_simuladas_no_envian_1b8edf52") else tr("ui_prueba_el_enlace_con_ad349edb"),
                        style = MaterialTheme.typography.labelSmall, color = scheme.onSurfaceVariant)
                }
                if (detailed && devices.count { it.testable } > 1)
                    TextButton(enabled = active == null, onClick = { controller.launch(devices.filter { it.testable }) }) { Text(tr("ui_probar_todos_17db729b")) }
            }
            devices.forEach { device ->
                key(device.address) {
                    val ownTest = active == device.address
                    val running = device.remoteTesting || (ownTest && !device.sharedLan)
                    val result = if (device.sharedLan) device.lastTest else controller.results[device.address] ?: device.lastTest
                    if (device.disconnected) {
                        Row(Modifier.fillMaxWidth().padding(7.dp), verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            device.type?.let { DeviceGlyph(it, Modifier.size(25.dp), scheme.onSurfaceVariant) }
                            Column(Modifier.weight(1f)) {
                                Text(device.name, style = MaterialTheme.typography.labelLarge)
                                Text(tr("ui_desconectado_079e113a") + device.transport, style = MaterialTheme.typography.labelSmall)
                            }
                        }
                    } else if (!detailed) DockDeviceSummary(device, result)
                    else DockDeviceCard(device, localType, running, result, active == null, ownTest,
                        onTest = { controller.launch(listOf(device)) }, onCancel = { controller.job?.cancel(); if (device.sharedLan) onCancelLan?.invoke() },
                        onClose = if (simulated) null else onCloseDevice?.let { close -> { close(device) } })
                }
            }
        }
    }
}

internal fun dockSignalLevel(device: DockDevice, result: DockDeviceTestResult?): Int? =
    when (result) {
        is DockDeviceTestResult.Measured -> device.signalBars ?: if (result.quality == LinkQuality.STABLE) 4 else 2
        DockDeviceTestResult.NoResponse, DockDeviceTestResult.TimedOut -> 0
        else -> device.signalBars
    }

internal fun notchLinkTint(level: Int?, lightInk: Boolean): Color = when (level) {
    4, 3 -> if (lightInk) Color(0xFF9CE0AD) else Color(0xFF24693A)
    2 -> if (lightInk) Color(0xFFFFD18A) else Color(0xFF845206)
    1, 0 -> if (lightInk) Color(0xFFFFA9AE) else Color(0xFF9E2635)
    else -> if (lightInk) Color(0xFFE4EAF0) else Color(0xFF58616D)
}

internal fun dockQuality(level: Int?): String = when (level) {
    4 -> tr("ui_estable_e9c0f487")
    3 -> tr("ui_buena_eee700bf")
    2 -> tr("ui_variable_19de69cb")
    1 -> tr("ui_debil_a2bc7084")
    0 -> tr("ui_sin_respuesta_a54b21ac")
    else -> tr("ui_sin_medicion_deaa43b4")
}

@Composable
private fun DockDeviceSummary(device: DockDevice, result: DockDeviceTestResult?) {
    val scheme = MaterialTheme.colorScheme
    val level = dockSignalLevel(device, result)
    val tone = notchLinkTint(level, scheme.onSurfaceVariant.luminance() > .5f)
    val icon = if (device.usb) InteriorIcon.USB else if (device.wifi) InteriorIcon.SENAL else InteriorIcon.LAN
    Row(
        Modifier.fillMaxWidth().background(scheme.surfaceVariant, RoundedCornerShape(8.dp))
            .padding(horizontal = 7.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically
    ) {
        Box(Modifier.size(22.dp), contentAlignment = Alignment.Center) {
            device.type?.let { DeviceGlyph(it, Modifier.size(19.dp), tone) }
                ?: InteriorGlyph(icon, Modifier.size(17.dp), tone)
        }
        Text(device.name, Modifier.weight(1f), style = MaterialTheme.typography.labelMedium,
            fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
        Text(device.type?.labelEs ?: tr("ui_equipo_f1a8668d"), style = MaterialTheme.typography.labelSmall, maxLines = 1)
        InteriorGlyph(icon, Modifier.size(13.dp).semantics { contentDescription = device.transport }, tone)
        if (!device.usb || result != null) DockSignalBars(level, dockQuality(level))
    }
}

@Composable
private fun DockDeviceCard(
    device: DockDevice, localType: DeviceType?, running: Boolean, result: DockDeviceTestResult?,
    enabled: Boolean, ownTest: Boolean, onTest: () -> Unit, onCancel: () -> Unit, onClose: (() -> Unit)?
) {
    val palette = MaterialTheme.colorScheme
    val linkIcon = if (device.usb) InteriorIcon.USB else if (device.wifi) InteriorIcon.SENAL else InteriorIcon.LAN
    val measured = result as? DockDeviceTestResult.Measured
    val count = dockSignalLevel(device, result)
    val quality = dockQuality(count)
    val linkTone = notchLinkTint(count, palette.onSurfaceVariant.luminance() > .5f)
    val status = when {
        running -> tr("ui_probando_f0842ce3")
        measured != null -> measured.latencyMs?.let { "$it ms" } ?: tr("ui_prueba_simulada_completada_d412f4d9")
        device.liveLatencyMs!=null -> "${device.liveLatencyMs} ms"
        result == DockDeviceTestResult.NoResponse -> tr("ui_el_equipo_no_respondio_cbc80ac1")
        result == DockDeviceTestResult.TimedOut -> tr("ui_tiempo_agotado_el_equipo_6bb4a602")
        result == DockDeviceTestResult.Unavailable || !device.testable -> tr("ui_no_se_pudo_medir_b0022a3e")
        else -> tr("ui_sin_probar_b47db8fe")
    }
    Surface(Modifier.fillMaxWidth(), shape = materialShape(RoundedCornerShape(10.dp)), color = palette.surfaceVariant,
        contentColor = palette.onSurfaceVariant) {
        Column(Modifier.padding(8.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp),
                    verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(32.dp).background(palette.secondaryContainer, RoundedCornerShape(7.dp)),
                        contentAlignment = Alignment.Center) {
                        device.type?.let { DeviceGlyph(it, Modifier.size(21.dp), palette.onSecondaryContainer) }
                            ?: InteriorGlyph(linkIcon, Modifier.size(18.dp), palette.onSecondaryContainer)
                    }
                    Column(Modifier.weight(1f)) {
                        Text(device.name, fontWeight = FontWeight.Bold, style = MaterialTheme.typography.labelLarge,
                            maxLines = 2, overflow = TextOverflow.Ellipsis)
                        Text(device.type?.labelEs ?: tr("ui_equipo_f1a8668d"), style = MaterialTheme.typography.labelSmall)
                    }
                }
                Column(Modifier.weight(.78f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    Row(Modifier.background(linkTone.copy(alpha = .14f), RoundedCornerShape(6.dp)).padding(4.dp),
                        horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                        InteriorGlyph(linkIcon, Modifier.size(12.dp), linkTone)
                        Text(device.transport, color = linkTone, style = MaterialTheme.typography.labelSmall)
                    }
                    if (!device.usb || result != null) {
                        DockSignalBars(count, quality)
                        Text(quality, style = MaterialTheme.typography.labelSmall)
                    }
                    Text(status, style = MaterialTheme.typography.labelSmall)
                }
            }
            ConnectionAge(device.verifiedSince)?.let{ Text(it,style=MaterialTheme.typography.labelMedium,color=palette.onSurface) }
            if(device.recentOperations.isNotEmpty()){
                Text(tr("core_peer_recent_activity"),style=MaterialTheme.typography.labelMedium,fontWeight=FontWeight.Bold)
                device.recentOperations.take(3).forEach{operation->
                    Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(6.dp),verticalAlignment=Alignment.CenterVertically){
                        Text(operation.name,Modifier.weight(1f),maxLines=1,overflow=TextOverflow.Ellipsis,style=MaterialTheme.typography.labelSmall)
                        val label=when(operation.state){
                            "received"->tr("core_peer_received")
                            "delivered"->tr("core_peer_delivered")
                            else->com.cremacloud.core.workspaceByteSize(operation.bytes.coerceAtLeast(0))
                        }
                        Text(label,style=MaterialTheme.typography.labelSmall)
                    }
                }
            }
            AnimatedVisibility(running || result != null) {
                DockLinkAnimation(device, localType, linkIcon, running, result)
            }
            OutlinedButton(
                onClick = if (ownTest) onCancel else onTest,
                enabled = ownTest || (!running && enabled && device.testable),
                modifier = Modifier.fillMaxWidth().semantics {
                    contentDescription = if (running) tr("ui_cancelar_prueba_de_ba1b8782", device.name) else tr("ui_probar_d59d3445", device.name)
                }
            ) { Text(if (ownTest) tr("ui_cancelar_c111e0ab") else if (running) tr("ui_probando_f0842ce3") else if (result != null) tr("ui_volver_a_probar_011463ea") else tr("ui_probar_conexion_9567522c")) }
            if (onClose != null) TextButton(onClick = onClose, enabled = !running, modifier = Modifier.fillMaxWidth()) {
                Text(if (device.usb) tr("ui_cerrar_tunel_usb_2e0288fb") else tr("ui_desconectar_de_lan_cb608363"))
            }
        }
    }
}

@Composable
internal fun DockSignalBars(count: Int?, label: String, tintOverride: Color? = null) {
    val palette = MaterialTheme.colorScheme
    val filled = (count ?: 0).coerceIn(0, 4)
    val tint = tintOverride ?: notchLinkTint(count, palette.onSurfaceVariant.luminance() > .5f)
    Canvas(Modifier.size(width = 39.dp, height = 15.dp).semantics {
        contentDescription = if (count == null) tr("ui_calidad_sin_medicion_26ec754c") else tr("ui_de_barras_2323dbe7", label, filled)
    }) {
        val gap = 3.dp.toPx()
        val width = (size.width - 3 * gap) / 4
        repeat(4) { index ->
            val h = size.height * (.34f + .22f * index)
            drawRoundRect(if (index < filled) tint else palette.outlineVariant,
                Offset(index * (width + gap), size.height - h), Size(width, h), CornerRadius(1.dp.toPx()))
        }
    }
}

@Composable
private fun DockLinkAnimation(
    device: DockDevice, localType: DeviceType?, linkIcon: InteriorIcon,
    running: Boolean, result: DockDeviceTestResult?
) {
    val palette = MaterialTheme.colorScheme
    val tone = if (running) palette.primary else
        notchLinkTint(dockSignalLevel(device, result), palette.onSurfaceVariant.luminance() > .5f)
    Row(Modifier.fillMaxWidth().padding(horizontal = 6.dp), verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(7.dp)) {
        Box(Modifier.size(24.dp).semantics { contentDescription = tr("ui_este_dispositivo_2ec91ac1") }) {
            localType?.let { DeviceGlyph(it, Modifier.fillMaxSize(), tone) }
                ?: InteriorGlyph(InteriorIcon.PC, Modifier.fillMaxSize(), tone)
        }
        val fraction = if (running) {
            val pulse = rememberInfiniteTransition(label = tr("ui_prueba_de_enlace_420b7095"))
            val value by pulse.animateFloat(0f, 1f, infiniteRepeatable(tween(700), RepeatMode.Reverse),
                label = tr("ui_ida_y_vuelta_a9645a16"))
            value
        } else 0f
        Canvas(Modifier.weight(1f).height(20.dp)) {
            val y = size.height / 2
            drawLine(tone.copy(alpha = .7f), Offset(0f, y), Offset(size.width, y), 2.dp.toPx(), StrokeCap.Round,
                pathEffect = if (device.usb) null else PathEffect.dashPathEffect(floatArrayOf(5.dp.toPx(), 4.dp.toPx())))
            if (running) drawCircle(tone, 4.dp.toPx(), Offset(size.width * fraction, y))
        }
        Box(Modifier.size(24.dp).semantics { contentDescription = device.name }) {
            device.type?.let { DeviceGlyph(it, Modifier.fillMaxSize(), tone) }
                ?: InteriorGlyph(linkIcon, Modifier.fillMaxSize(), tone)
        }
    }
}
