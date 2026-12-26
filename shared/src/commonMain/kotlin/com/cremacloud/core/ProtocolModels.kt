package com.cremacloud.core

import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow

object CremaProtocol {
    const val APP_NAME = "Crema Cloud"
    const val SCHEMA_VERSION = 1
    const val DEFAULT_HTTP_PORT = 8765
    const val DEFAULT_DISCOVERY_PORT = 8766
    const val DISCOVERY_REQUEST_MAGIC = "CREMA_CLOUD_DISCOVER_V1"
    val VALID_SLOTS = listOf(1, 2, 3)

    private val TITLE_ID_REGEX = Regex("^[0-9A-F]{16}$")
    private val PERSISTENT_ID_REGEX = Regex("^[0-9a-fA-F]{8}$")

    fun normalizeTitleId(titleId: String): String {
        val cleaned = titleId.trim().uppercase()
        require(TITLE_ID_REGEX.matches(cleaned)) {
            tr("core_profile_title_id_invalid", titleId)
        }
        return cleaned
    }

    fun normalizePersistentId(persistentId: String): String {
        val cleaned = persistentId.trim().lowercase()
        require(PERSISTENT_ID_REGEX.matches(cleaned)) {
            tr("core_persistent_id_invalid", persistentId)
        }
        return cleaned
    }

    fun validateSlot(slot: Int): Int {
        require(slot in VALID_SLOTS) { tr("core_slot_invalid", slot) }
        return slot
    }

    fun cloudSlotPaths(titleId: String, slot: Int): Pair<String, String> {
        val tid = normalizeTitleId(titleId)
        val validSlot = validateSlot(slot)
        val base = "WiiUCloudSync/v$SCHEMA_VERSION/$tid/slot_$validSlot"
        return "$base/save.zip" to "$base/metadata.json"
    }
}

enum class DeviceType(val wireValue: String, private val labelKey: String) {
    WIIU_PLUGIN("wiiu_plugin", "core_device_wiiu_plugin"),
    WIIU_APP("wiiu_app", "core_device_wiiu_app"),
    WINDOWS_CEMU("windows_cemu", "core_device_windows_cemu"),
    ANDROID_CEMU("android_cemu", "core_device_android_cemu"),
    ANDROID_TABLET("android_tablet", "core_device_android_tablet");

    val labelEs: String get() = tr(labelKey)

    val isAndroid: Boolean get() = this == ANDROID_CEMU || this == ANDROID_TABLET

    fun displayName(name: String): String {
        val trimmed = name.trim()
        if (this != WIIU_APP && this != WIIU_PLUGIN) return trimmed.ifBlank { labelEs }
        return trimmed.takeUnless {
            it.isEmpty() || it.matches(Regex("Wii\\s*U(?:\\s*[( ._-]*(?:wup|wuhb|wps|app|plugin)[) ._-]*)*", RegexOption.IGNORE_CASE))
        } ?: "Wii U"
    }

    companion object {
        fun fromWire(value: String): DeviceType =
            when (value.trim().lowercase()) {
                "android", "phone", "mobile" -> ANDROID_CEMU
                "tablet" -> ANDROID_TABLET
                "wiiu", "wiiu_wup", "wiiu_wuhb" -> WIIU_APP
                else -> entries.firstOrNull { it.wireValue.equals(value.trim(), true) } ?: WINDOWS_CEMU
            }
    }
}

enum class SyncDecision {
    UP_TO_DATE,
    CLEAN_UPLOAD,
    CLEAN_DOWNLOAD,
    CONFLICT
}

fun decideSyncAction(
    localSha256: String?,
    remoteSha256: String?,
    lastSyncedSha256: String?
): SyncDecision {
    if (localSha256 == null && remoteSha256 == null) return SyncDecision.UP_TO_DATE
    if (localSha256 == remoteSha256) return SyncDecision.UP_TO_DATE
    if (remoteSha256 == null) return SyncDecision.CLEAN_UPLOAD
    if (localSha256 == null) return SyncDecision.CLEAN_DOWNLOAD
    if (lastSyncedSha256 == null) return SyncDecision.CONFLICT

    val localChanged = localSha256 != lastSyncedSha256
    val remoteChanged = remoteSha256 != lastSyncedSha256
    return when {
        localChanged && remoteChanged -> SyncDecision.CONFLICT
        localChanged -> SyncDecision.CLEAN_UPLOAD
        remoteChanged -> SyncDecision.CLEAN_DOWNLOAD
        else -> SyncDecision.UP_TO_DATE
    }
}

data class PingResponse(
    val app: String,
    val protocolVersion: Int,
    val deviceName: String,
    val deviceType: DeviceType,
    val timestamp: String,
    val roundTripMs: Long = 0
)

data class ReceivedTestPacket(
    val packetId: String,
    val senderName: String,
    val senderDeviceType: DeviceType,
    val senderAddress: String,
    val message: String,
    val payloadSizeBytes: Int,
    val sha256: String,
    val sha256Valid: Boolean,
    val sentAt: String,
    val receivedAt: String
)

data class TestPacketAck(
    val packetId: String,
    val status: String,
    val verifiedSha256: Boolean,
    val payloadSizeBytes: Int,
    val serverName: String,
    val serverDeviceType: DeviceType,
    val receivedAt: String,
    val echoMessage: String,
    val roundTripMs: Long = 0
)

data class DiscoveredServer(
    val deviceName: String,
    val deviceType: DeviceType,
    val host: String,
    val port: Int,
    val protocolVersion: Int
) {
    val baseUrl: String get() = "http://$host:$port"
}

data class LocalServerState(
    val isRunning: Boolean = false,
    val port: Int = CremaProtocol.DEFAULT_HTTP_PORT,
    val discoveryPort: Int = CremaProtocol.DEFAULT_DISCOVERY_PORT,
    val deviceName: String = "",
    val storageRoot: String = "",
    val localAddresses: List<String> = emptyList(),
    val statusKey: String = "core_server_stopped",
    val lastError: String? = null,
    val boundDiscoveryPort: Int? = null
) {
    /** Compute the UI label on read so a running connection changes language without restart. */
    val statusMessage: String get() = if (statusKey == "core_server_active_port") {
        val note = boundDiscoveryPort?.let { tr("core_udp_note", it) }
            ?: if (discoveryPort >= 0) tr("core_udp_direct_note", discoveryPort) else ""
        tr(statusKey, port, note)
    } else tr(statusKey)
}

data class SentPacketRecord(
    val id: String,
    val targetUrl: String,
    val message: String,
    val payloadSizeBytes: Int,
    val sha256: String,
    val success: Boolean,
    val summary: String,
    val roundTripMs: Long,
    val timestamp: String
)

enum class DockProbePhase { RUNNING, STABLE, WEAK, FAILED, UNAVAILABLE, TIMED_OUT }
data class DockProbeStatus(
    val phase: DockProbePhase, val latencyMs: Long? = null,
    val measureHere: Boolean = false, val requestId: String? = null
)

internal fun acceptsDockProbe(previous: DockProbeStatus?, next: DockProbeStatus): Boolean {
    // Legacy status is still readable, but cannot overwrite an identified in-flight session.
    if (previous?.requestId == null) return next.requestId == null || next.phase == DockProbePhase.RUNNING
    if (previous.requestId == next.requestId) return previous.phase == DockProbePhase.RUNNING ||
        next.phase != DockProbePhase.RUNNING && previous.phase == next.phase
    if (next.requestId == null) return previous.phase != DockProbePhase.RUNNING
    return next.phase == DockProbePhase.RUNNING && previous.phase != DockProbePhase.RUNNING
}

data class VerifiedPeer(
    val peerIp: String,
    val peerName: String,
    val peerDeviceType: DeviceType,
    val pingVerified: Boolean,
    val packetVerified: Boolean,
    val verifiedAt: String,
    val dockProbe: DockProbeStatus? = null,
    val liveLatencyMs:Long? = null
) {
    val isReady: Boolean get() = pingVerified && packetVerified
}

data class PeerDisconnect(val peer: VerifiedPeer, val intentional: Boolean)

interface LocalServerEngine {
    val state: StateFlow<LocalServerState>
    val receivedPackets: StateFlow<List<ReceivedTestPacket>>
    val verifiedPeers: StateFlow<List<VerifiedPeer>>
    val remoteDisconnects: SharedFlow<String>
    val peerDisconnects: SharedFlow<PeerDisconnect>? get() = null
    fun closePeer(peerIp: String): Boolean = false

    suspend fun start(
        port: Int = CremaProtocol.DEFAULT_HTTP_PORT,
        discoveryPort: Int = CremaProtocol.DEFAULT_DISCOVERY_PORT,
        deviceName: String,
        deviceType: DeviceType,
        storageRoot: String
    )

    suspend fun stop()
    fun clearPackets()
    fun clearConnections()
    fun publishDockProbe(peerIp: String, status: DockProbeStatus): Boolean = false
    fun refreshLocalAddresses()
    fun updateDeviceName(name: String)
}

interface LocalClientTransport {
    suspend fun ping(baseUrl: String): PingResponse
    suspend fun pingForQuality(baseUrl: String): PingResponse = ping(baseUrl)

    suspend fun sendTestPacket(
        baseUrl: String,
        senderName: String,
        senderDeviceType: DeviceType,
        message: String,
        payloadSizeBytes: Int
    ): TestPacketAck

    /** Only used after the person expressly requests a new connection. */
    suspend fun connectTestPacket(
        baseUrl: String,
        senderName: String,
        senderDeviceType: DeviceType,
        message: String,
        payloadSizeBytes: Int,
        reconnectChallenge: String
    ): TestPacketAck = sendTestPacket(baseUrl, senderName, senderDeviceType, message, payloadSizeBytes)

    suspend fun discoverServers(
        discoveryPort: Int = CremaProtocol.DEFAULT_DISCOVERY_PORT,
        timeoutMs: Int = 1200
    ): List<DiscoveredServer>
}

interface StorageProvider {
    suspend fun listTitles(): List<String>
    suspend fun listSlots(titleId: String): List<Int>
    suspend fun downloadBytes(remotePath: String): ByteArray?
    suspend fun uploadBytes(remotePath: String, bytes: ByteArray)
    suspend fun deleteSlot(titleId: String, slot: Int)
}
