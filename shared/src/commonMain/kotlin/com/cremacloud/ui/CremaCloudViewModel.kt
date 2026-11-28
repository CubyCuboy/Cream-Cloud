package com.cremacloud.ui

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.GameSystem
import com.cremacloud.core.GameTitle
import com.cremacloud.core.GameSeedCatalog
import com.cremacloud.core.DownloadedCover
import com.cremacloud.core.LocalClientTransport
import com.cremacloud.core.LocalServerEngine
import com.cremacloud.core.LocalServerState
import com.cremacloud.core.PlatformInfo
import com.cremacloud.core.ReceivedTestPacket
import com.cremacloud.core.SentPacketRecord
import com.cremacloud.core.TestPacketAck
import com.cremacloud.core.UsbBridge
import com.cremacloud.core.UsbBridgeState
import com.cremacloud.core.VerifiedPeer
import com.cremacloud.core.createLocalClientTransport
import com.cremacloud.core.createLocalServerEngine
import com.cremacloud.core.createUsbBridge
import com.cremacloud.core.currentIsoTimestamp
import com.cremacloud.core.getLocalLanAddresses
import com.cremacloud.core.getPlatformInfo
import com.cremacloud.core.loadPersistedDeviceName
import com.cremacloud.core.loadPersistedStartupDestination
import com.cremacloud.core.loadPersistedUiMode
import com.cremacloud.core.loadPersistedReceiveAlways
import com.cremacloud.core.notifyAndroid
import com.cremacloud.core.notifyArrivalVibration
import com.cremacloud.core.loadPersistedHiddenHistoryIds
import com.cremacloud.core.persistHiddenHistoryIds
import com.cremacloud.core.deleteSavedFile
import com.cremacloud.core.downloadGameCover
import com.cremacloud.core.listDownloadedCovers
import com.cremacloud.core.deleteCoverFile
import com.cremacloud.core.deleteAllCovers
import com.cremacloud.core.SharedServerBridge
import com.cremacloud.core.getConfiguredStorageFolderLabel
import com.cremacloud.core.openStorageFolder
import com.cremacloud.core.pickStorageFolderForApp
import com.cremacloud.core.persistDeviceName
import com.cremacloud.core.startBackgroundService
import com.cremacloud.core.stopBackgroundService
import com.cremacloud.core.persistStartupDestination
import com.cremacloud.core.persistUiMode
import com.cremacloud.core.persistReceiveAlways
import com.cremacloud.core.showDesktopNotification
import com.cremacloud.testtransfer.OutboxFileSummary
import com.cremacloud.testtransfer.TestTransferClientBridge
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.createTestTransferClient
import com.cremacloud.testtransfer.getClientDownloadsDirectory
import com.cremacloud.testtransfer.pickLocalTestFile
import com.cremacloud.testtransfer.scanExistingTransferFiles
import com.cremacloud.testtransfer.testTransferServerBridge
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

data class ClientUiState(
    val targetAddress: String = "",
    val packetMessage: String = "Hola desde Crema Cloud!",
    val selectedSizeBytes: Int = 64,
    val isDiscovering: Boolean = false,
    val isSending: Boolean = false,
    val discoveredServers: List<DiscoveredServer> = emptyList(),
    val pingPassed: Boolean = false,
    val packetPassed: Boolean = false,
    val verifiedServerLabel: String? = null,
    val statusBanner: String? = null,
    val isErrorBanner: Boolean = false,
    val sentHistory: List<SentPacketRecord> = emptyList(),
    // MÓDULO ACTIVO DE PRUEBA: campos de transferencia de archivos
    // (se reemplazarán con la sincronización real de guardados).
    val isTransferringFile: Boolean = false,
    val serverOutbox: List<OutboxFileSummary> = emptyList(),
    val clientTransferredFiles: List<TransferredFileRecord> = emptyList(),
    val transferBanner: String? = null,
    val mutualVerified: Boolean = false
) {
    val isConnectionVerified: Boolean get() = pingPassed && packetPassed
    // Con la verificación mutua basta: si un lado ya superó la prueba y lo reportó,
    // ambos lados quedan listos para compartir sin repetir la prueba.
    val canTransferFiles: Boolean get() = mutualVerified
}

enum class Screen {
    MODE_SELECT,
    CLOUD,
    LOCAL_TRANSPORT,
    LOCAL_USB,
    LOCAL_LAN,
    TRANSFER,
    CONFIG,
    COVERS
}

enum class UiMode { SIMPLE, ADVANCED }

data class ReceivePolicy(
    val alwaysAccept: Boolean = false,
    val sessionAccept: Boolean = false
)

enum class ReceiveConsentChoice {
    ACCEPT_ALWAYS,
    ACCEPT_ALWAYS_SESSION,
    ACCEPT_ONCE,
    DENY
}

data class AutoTestUiState(
    val visible: Boolean = false,
    val running: Boolean = false,
    val success: Boolean = false,
    val steps: List<String> = emptyList(),
    val currentStep: Int = -1,
    val error: String? = null
)

data class LastConnectionInfo(
    val transportLabel: String,
    val targetAddress: String,
    val success: Boolean,
    val timestamp: String,
    val detail: String?
)

enum class StartupDestination(val wireValue: String, val labelEs: String) {
    DEFAULT("default", "Menú principal"),
    CLOUD("cloud", "Nube"),
    USB("usb", "Por cable (USB)"),
    LAN("lan", "Servidor local (LAN)");

    companion object {
        fun fromWire(value: String?): StartupDestination =
            entries.firstOrNull { it.wireValue == value } ?: DEFAULT
    }
}

class CremaCloudViewModel(
    val platformInfo: PlatformInfo = getPlatformInfo(),
    private val serverEngine: LocalServerEngine = SharedServerBridge.engine,
    private val clientTransport: LocalClientTransport = SharedServerBridge.clientTransport,
    private val usbBridge: UsbBridge? = createUsbBridge(),
    private val testTransferClient: TestTransferClientBridge = SharedServerBridge.testTransferClient
) : ViewModel() {

    val serverState: StateFlow<LocalServerState> = serverEngine.state.stateIn(
        scope = viewModelScope,
        started = SharingStarted.Eagerly,
        initialValue = serverEngine.state.value
    )

    /** Global: un dispositivo es host si su servidor local está activo (LAN o USB). */
    val isHostDevice: Boolean
        get() = serverState.value.isRunning

    val receivedPackets: StateFlow<List<ReceivedTestPacket>> = serverEngine.receivedPackets.stateIn(
        scope = viewModelScope,
        started = SharingStarted.Eagerly,
        initialValue = emptyList()
    )

    val verifiedPeers: StateFlow<List<VerifiedPeer>> = serverEngine.verifiedPeers.stateIn(
        scope = viewModelScope,
        started = SharingStarted.Eagerly,
        initialValue = emptyList()
    )

    val usbState: StateFlow<UsbBridgeState> = usbBridge?.state ?: MutableStateFlow(UsbBridgeState(isSupported = false))

    /** IDs de registros ocultos del historial (persistidos entre sesiones). */
    private val _hiddenHistoryIds = MutableStateFlow(loadPersistedHiddenHistoryIds().toSet())
    val hiddenHistoryIds: StateFlow<Set<String>> = _hiddenHistoryIds.asStateFlow()

    /** Estado del menú de carátulas (GameTDB). */
    private val _coversSystem = MutableStateFlow(GameSystem.WIIU)
    val coversSystem: StateFlow<GameSystem> = _coversSystem.asStateFlow()

    private val _coversQuery = MutableStateFlow("")
    val coversQuery: StateFlow<String> = _coversQuery.asStateFlow()

    private val _coversResults = MutableStateFlow<List<GameTitle>>(emptyList())
    val coversResults: StateFlow<List<GameTitle>> = _coversResults.asStateFlow()

    private val _downloadedCovers = MutableStateFlow<List<DownloadedCover>>(emptyList())
    val downloadedCovers: StateFlow<List<DownloadedCover>> = _downloadedCovers.asStateFlow()

    /** Estado/mensaje de la última descarga de carátula (GameTDB). */
    private val _coverStatus = MutableStateFlow<String?>(null)
    val coverStatus: StateFlow<String?> = _coverStatus.asStateFlow()

    fun setCoversSystem(system: GameSystem) {
        _coversSystem.value = system
        searchCovers()
    }

    fun updateCoversQuery(query: String) {
        _coversQuery.value = query
    }

    fun searchCovers() {
        val q = _coversQuery.value.trim()
        _coversResults.value = if (q.isEmpty()) {
            emptyList()
        } else {
            GameSeedCatalog.search(q, _coversSystem.value)
        }
    }

    fun refreshDownloadedCovers() {
        viewModelScope.launch {
            _downloadedCovers.value = withContext(Dispatchers.IO) { listDownloadedCovers() }
        }
    }

    fun downloadCover(title: GameTitle) {
        viewModelScope.launch {
            _coverStatus.value = "Descargando carátula de ${title.name} (${title.titleId})…"
            val res = withContext(Dispatchers.IO) {
                downloadGameCover(title.system, title.titleId, title.name)
            }
            _coverStatus.value = if (res.ok) "${res.message} → ${res.savedPath}" else res.message
            refreshDownloadedCovers()
        }
    }

    fun downloadCoverByCode(code: String) {
        val system = _coversSystem.value
        val tid = code.trim()
        if (tid.isEmpty()) {
            _coverStatus.value = "Introduce un código de juego."
            return
        }
        val known = GameSeedCatalog.byCode(tid, system)
        if (known != null) {
            downloadCover(known)
            return
        }
        viewModelScope.launch {
            _coverStatus.value = "Descargando carátula de $tid (${system.labelEs})…"
            val res = withContext(Dispatchers.IO) { downloadGameCover(system, tid, null) }
            _coverStatus.value = if (res.ok) "${res.message} → ${res.savedPath}" else res.message
            refreshDownloadedCovers()
        }
    }

    fun downloadAllCovers(system: GameSystem) {
        viewModelScope.launch {
            val titles = GameSeedCatalog.titlesFor(system)
            if (titles.isEmpty()) {
                _coverStatus.value = "Sin títulos en el catálogo de ${system.labelEs}."
                return@launch
            }
            _coverStatus.value = "Descargando ${titles.size} carátulas de ${system.labelEs}…"
            var ok = 0
            var fail = 0
            titles.forEach { t ->
                val res = withContext(Dispatchers.IO) {
                    downloadGameCover(t.system, t.titleId, t.name)
                }
                if (res.ok) ok++ else fail++
            }
            _coverStatus.value = "Descarga masiva de ${system.labelEs} terminada: $ok OK, $fail con error."
            refreshDownloadedCovers()
        }
    }

    fun deleteCover(cover: DownloadedCover) {
        viewModelScope.launch {
            val deleted = withContext(Dispatchers.IO) { deleteCoverFile(cover.titleId, cover.system) }
            _coverStatus.value = if (deleted) {
                "Carátula de ${cover.name ?: cover.titleId} eliminada."
            } else {
                "No se pudo eliminar la carátula de ${cover.titleId}."
            }
            refreshDownloadedCovers()
        }
    }

    fun deleteAllCoversFor(system: GameSystem) {
        viewModelScope.launch {
            val n = withContext(Dispatchers.IO) { deleteAllCovers(system) }
            _coverStatus.value = "Se eliminaron $n carátulas de ${system.labelEs}."
            refreshDownloadedCovers()
        }
    }

    private val serverTransferBridge = serverEngine.testTransferServerBridge()

    private val baseServerReceivedFiles: StateFlow<List<TransferredFileRecord>> =
        serverTransferBridge?.receivedFiles ?: MutableStateFlow(emptyList())

    val serverReceivedFiles: StateFlow<List<TransferredFileRecord>> =
        combine(baseServerReceivedFiles, _hiddenHistoryIds) { files, hidden ->
            if (hidden.isEmpty()) files else files.filter { it.id !in hidden }
        }.stateIn(viewModelScope, SharingStarted.Eagerly, emptyList())

    val serverOutboxFiles: StateFlow<List<OutboxFileSummary>> =
        serverTransferBridge?.outboxFiles ?: MutableStateFlow(emptyList())

    private val _deviceNameInput = MutableStateFlow(loadPersistedDeviceName() ?: platformInfo.defaultDeviceName)
    val deviceNameInput: StateFlow<String> = _deviceNameInput.asStateFlow()

    private val _startupDestination =
        MutableStateFlow(StartupDestination.fromWire(loadPersistedStartupDestination()))
    val startupDestination: StateFlow<StartupDestination> = _startupDestination.asStateFlow()

    fun setStartupDestination(destination: StartupDestination) {
        _startupDestination.value = destination
        persistStartupDestination(destination.wireValue)
    }

    private val _portInput = MutableStateFlow(CremaProtocol.DEFAULT_HTTP_PORT.toString())
    val portInput: StateFlow<String> = _portInput.asStateFlow()

    private val _clientState = MutableStateFlow(
        ClientUiState(
            targetAddress = getLocalLanAddresses().firstOrNull()
                ?.let { "$it:${CremaProtocol.DEFAULT_HTTP_PORT}" }
                ?: "127.0.0.1:${CremaProtocol.DEFAULT_HTTP_PORT}"
        )
    )
    val clientState: StateFlow<ClientUiState> =
        combine(_clientState, _hiddenHistoryIds) { s, hidden ->
            if (hidden.isEmpty()) {
                s
            } else {
                s.copy(
                    clientTransferredFiles = s.clientTransferredFiles.filter { it.id !in hidden },
                    sentHistory = s.sentHistory.filter { it.id !in hidden }
                )
            }
        }.stateIn(viewModelScope, SharingStarted.Eagerly, _clientState.value)

    fun updateDeviceName(name: String) {
        _deviceNameInput.value = name
        persistDeviceName(name)
    }

    fun updatePortInput(port: String) {
        _portInput.value = port.filter { it.isDigit() }.take(5)
    }

    fun refreshLocalIps() {
        serverEngine.refreshLocalAddresses()
    }

    fun toggleServer() {
        viewModelScope.launch {
            if (serverState.value.isRunning) {
                serverEngine.stop()
            } else {
                val parsedPort = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
                    ?: CremaProtocol.DEFAULT_HTTP_PORT
                _portInput.value = parsedPort.toString()
                serverEngine.start(
                    port = parsedPort,
                    discoveryPort = CremaProtocol.DEFAULT_DISCOVERY_PORT,
                    deviceName = _deviceNameInput.value,
                    deviceType = platformInfo.deviceType,
                    storageRoot = platformInfo.defaultStorageRoot
                )
            }
            if (!serverState.value.isRunning) {
                val err = serverState.value.lastError
                _clientState.update {
                    it.copy(
                        statusBanner = "No se pudo iniciar el servidor" + (err?.let { ": $it" } ?: ""),
                        isErrorBanner = true
                    )
                }
            }
            refreshBackgroundService()
        }
    }

    private fun refreshBackgroundService() {
        val active = serverState.value.isRunning || _clientState.value.canTransferFiles
        if (active) startBackgroundService() else stopBackgroundService()
    }

    fun clearReceivedPackets() {
        serverEngine.clearPackets()
    }

    fun updateTargetAddress(address: String) {
        SharedServerBridge.lastTargetUrl = address
        _clientState.update { current ->
            if (current.targetAddress == address) {
                current
            } else {
                current.copy(
                    targetAddress = address,
                    pingPassed = false,
                    packetPassed = false,
                    verifiedServerLabel = null,
                    serverOutbox = emptyList(),
                    transferBanner = null
                )
            }
        }
    }

    fun useUsbLoopbackTarget() {
        updateTargetAddress("127.0.0.1:${CremaProtocol.DEFAULT_HTTP_PORT}")
        _clientState.update {
            it.copy(
                statusBanner = "Destino configurado para cable USB (127.0.0.1:${CremaProtocol.DEFAULT_HTTP_PORT}). Activa el túnel USB en la PC.",
                isErrorBanner = false
            )
        }
    }

    fun updatePacketMessage(message: String) {
        _clientState.update { it.copy(packetMessage = message) }
    }

    fun selectPayloadSize(sizeBytes: Int) {
        _clientState.update { it.copy(selectedSizeBytes = sizeBytes) }
    }

    fun selectDiscoveredServer(server: DiscoveredServer) {
        updateTargetAddress("${server.host}:${server.port}")
        _clientState.update {
            it.copy(
                statusBanner = "Seleccionado: ${server.deviceName} (${server.deviceType.labelEs}) en ${server.baseUrl}",
                isErrorBanner = false
            )
        }
    }

    /**
     * Acepta manualmente un servidor descubierto en la red local y ejecuta la
     * prueba de conexión automáticamente (Ping + paquetes). Así, con solo
     * aceptar, una de las dos partes verifica la conexión y ambos quedan listos.
     */
    fun acceptDiscoveredServer(server: DiscoveredServer) {
        selectDiscoveredServer(server)
        runAutoTest()
    }

    fun discoverLanServers() {
        if (_clientState.value.isDiscovering) return
        viewModelScope.launch {
            _clientState.update {
                it.copy(
                    isDiscovering = true,
                    statusBanner = "Buscando servidores Crema Cloud en la red local...",
                    isErrorBanner = false
                )
            }
            val result = runCatching {
                clientTransport.discoverServers(
                    discoveryPort = CremaProtocol.DEFAULT_DISCOVERY_PORT,
                    timeoutMs = 1400
                )
            }
            result.fold(
                onSuccess = { servers ->
                    val banner = if (servers.isEmpty()) {
                        "No se detectaron servidores por broadcast UDP. Si el router bloquea broadcast o usas USB, usa IP/USB directo."
                    } else {
                        "Se encontraron ${servers.size} servidor(es) en la red local."
                    }
                    _clientState.update {
                        it.copy(
                            isDiscovering = false,
                            discoveredServers = servers,
                            statusBanner = banner,
                            isErrorBanner = false
                        )
                    }
                },
                onFailure = { err ->
                    _clientState.update {
                        it.copy(
                            isDiscovering = false,
                            statusBanner = "Error al buscar en LAN: ${err.message ?: err::class.simpleName}",
                            isErrorBanner = true
                        )
                    }
                }
            )
        }
    }

    fun pingTarget() {
        val target = _clientState.value.targetAddress.trim()
        if (target.isEmpty() || _clientState.value.isSending) return
        viewModelScope.launch {
            _clientState.update {
                it.copy(
                    isSending = true,
                    statusBanner = "Haciendo ping a $target...",
                    isErrorBanner = false
                )
            }
            val result = runCatching { clientTransport.ping(target) }
            result.fold(
                onSuccess = { pong ->
                    _clientState.update {
                        it.copy(
                            isSending = false,
                            pingPassed = true,
                            verifiedServerLabel = "${pong.deviceName} (${pong.deviceType.labelEs})",
                            statusBanner = "Ping exitoso con ${pong.deviceName} · ${pong.roundTripMs} ms. Ahora envía un paquete de prueba.",
                            isErrorBanner = false
                        )
                    }
                    refreshMutualVerification()
                    recordConnectionAttempt(true, null)
                },
                onFailure = { err ->
                    _clientState.update {
                        it.copy(
                            isSending = false,
                            pingPassed = false,
                            statusBanner = "Sin respuesta de $target: ${err.message ?: err::class.simpleName}",
                            isErrorBanner = true
                        )
                    }
                    recordConnectionAttempt(false, err.message ?: "timeout")
                }
            )
        }
    }

    fun sendTestPacket() {
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (target.isEmpty() || state.isSending) return
        val message = state.packetMessage.trim().ifEmpty { "Paquete de prueba Crema Cloud" }

        viewModelScope.launch {
            _clientState.update {
                it.copy(
                    isSending = true,
                    statusBanner = "Enviando paquete (${state.selectedSizeBytes} B) a $target...",
                    isErrorBanner = false
                )
            }
            val result = runCatching {
                clientTransport.sendTestPacket(
                    baseUrl = target,
                    senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                    senderDeviceType = platformInfo.deviceType,
                    message = message,
                    payloadSizeBytes = state.selectedSizeBytes
                )
            }
            result.fold(
                onSuccess = { ack ->
                    val record = SentPacketRecord(
                        id = ack.packetId,
                        targetUrl = target,
                        message = message,
                        payloadSizeBytes = ack.payloadSizeBytes,
                        sha256 = if (ack.verifiedSha256) "SHA-256 verificado" else "SHA-256 no verificado",
                        success = ack.verifiedSha256,
                        summary = "ACK de ${ack.serverName} (${ack.serverDeviceType.labelEs})",
                        roundTripMs = ack.roundTripMs,
                        timestamp = ack.receivedAt.ifEmpty { currentIsoTimestamp() }
                    )
                    val packetOk = ack.verifiedSha256
                    val bothReady = state.pingPassed && packetOk
                    val bannerText = if (bothReady) {
                        "Conexión exitosa con ${ack.serverName}: Ping y paquete verificados. Listo para pasar imágenes y archivos."
                    } else if (packetOk) {
                        "Paquete verificado (${ack.roundTripMs} ms). Haz 'Ping servidor' para completar la verificación."
                    } else {
                        "Paquete recibido sin verificación SHA-256."
                    }
                    _clientState.update {
                        it.copy(
                            isSending = false,
                            packetPassed = packetOk,
                            verifiedServerLabel = "${ack.serverName} (${ack.serverDeviceType.labelEs})",
                            statusBanner = bannerText,
                            isErrorBanner = !packetOk,
                            sentHistory = (listOf(record) + it.sentHistory).take(50)
                        )
                    }
                    if (bothReady) {
                        refreshServerOutbox()
                        refreshMutualVerification()
                    }
                },
                onFailure = { err ->
                    val errText = err.message ?: err::class.simpleName ?: "Error desconocido"
                    val record = SentPacketRecord(
                        id = "err-${System.nanoTime()}",
                        targetUrl = target,
                        message = message,
                        payloadSizeBytes = state.selectedSizeBytes,
                        sha256 = "-",
                        success = false,
                        summary = errText,
                        roundTripMs = 0,
                        timestamp = currentIsoTimestamp()
                    )
                    _clientState.update {
                        it.copy(
                            isSending = false,
                            packetPassed = false,
                            statusBanner = "Error enviando paquete: $errText",
                            isErrorBanner = true,
                            sentHistory = (listOf(record) + it.sentHistory).take(50)
                        )
                    }
                }
            )
        }
    }

    // --- USB ADB Bridge (Desktop only) ---

    private val _lastConnection = MutableStateFlow<LastConnectionInfo?>(null)
    val lastConnection: StateFlow<LastConnectionInfo?> = _lastConnection.asStateFlow()

    @Volatile
    private var hasConnectedBefore = false
    @Volatile
    private var autoRecoverRunning = false

    private fun recordConnectionAttempt(success: Boolean, detail: String?) {
        val target = _clientState.value.targetAddress.trim()
        val transportLabel = if (target.startsWith("127.0.0.1")) "Cable USB" else "LAN"
        _lastConnection.value = LastConnectionInfo(
            transportLabel = transportLabel,
            targetAddress = target.ifBlank { "-" },
            success = success,
            timestamp = currentIsoTimestamp(),
            detail = detail
        )
    }

    private val _testShareVisible = MutableStateFlow(false)
    val testShareVisible: StateFlow<Boolean> = _testShareVisible.asStateFlow()

    fun openTestShare() {
        _testShareVisible.value = true
    }

    fun closeTestShare() {
        _testShareVisible.value = false
    }

    private val _uiMode =
        MutableStateFlow(if (loadPersistedUiMode() == "advanced") UiMode.ADVANCED else UiMode.SIMPLE)
    val uiMode: StateFlow<UiMode> = _uiMode.asStateFlow()

    fun setUiMode(mode: UiMode) {
        persistUiMode(if (mode == UiMode.ADVANCED) "advanced" else "simple")
        _uiMode.value = mode
    }

    private val _receivePolicy = MutableStateFlow(ReceivePolicy(alwaysAccept = loadPersistedReceiveAlways()))
    val receivePolicy: StateFlow<ReceivePolicy> = _receivePolicy.asStateFlow()

    fun setReceiveAlwaysAccept(value: Boolean) {
        persistReceiveAlways(value)
        _receivePolicy.update { it.copy(alwaysAccept = value) }
    }

    fun setSessionAccept(value: Boolean) {
        _receivePolicy.update { it.copy(sessionAccept = value) }
    }

    private val _storageFolderLabel = MutableStateFlow(getConfiguredStorageFolderLabel())
    val storageFolderLabel: StateFlow<String?> = _storageFolderLabel.asStateFlow()

    fun pickStorageFolder() {
        pickStorageFolderForApp { ok, label ->
            if (ok) {
                _storageFolderLabel.value = label
            }
        }
    }

    private val _pendingReceive = MutableStateFlow<OutboxFileSummary?>(null)
    val pendingReceive: StateFlow<OutboxFileSummary?> = _pendingReceive.asStateFlow()

    fun requestDownload(item: OutboxFileSummary) {
        val policy = _receivePolicy.value
        if (policy.alwaysAccept || policy.sessionAccept) {
            downloadFromServerOutbox(item)
        } else {
            _pendingReceive.value = item
        }
    }

    fun resolveReceive(choice: ReceiveConsentChoice) {
        val item = _pendingReceive.value ?: return
        when (choice) {
            ReceiveConsentChoice.DENY -> _pendingReceive.value = null
            ReceiveConsentChoice.ACCEPT_ONCE -> {
                _pendingReceive.value = null
                downloadFromServerOutbox(item)
            }
            ReceiveConsentChoice.ACCEPT_ALWAYS_SESSION -> {
                _receivePolicy.update { it.copy(sessionAccept = true) }
                _pendingReceive.value = null
                downloadFromServerOutbox(item)
            }
            ReceiveConsentChoice.ACCEPT_ALWAYS -> {
                setReceiveAlwaysAccept(true)
                _pendingReceive.value = null
                downloadFromServerOutbox(item)
            }
        }
    }

    fun closeConnection() {
        _clientState.update {
            it.copy(
                pingPassed = false,
                packetPassed = false,
                verifiedServerLabel = null,
                serverOutbox = emptyList(),
                transferBanner = null,
                statusBanner = "Conexión cerrada.",
                isErrorBanner = false
            )
        }
        refreshBackgroundService()
    }

    fun refreshUsbDevices() {
        val bridge = usbBridge ?: return
        viewModelScope.launch {
            bridge.refreshDevices()
        }
    }

    fun reconnectUsb() {
        viewModelScope.launch {
            ensureUsbPcReady()
            val target = _clientState.value.targetAddress.trim()
                .ifEmpty { "127.0.0.1:${CremaProtocol.DEFAULT_HTTP_PORT}" }
            _clientState.update {
                it.copy(
                    statusBanner = "Comprobando túnel USB en $target...",
                    isErrorBanner = false
                )
            }
            runCatching { clientTransport.ping(target) }
                .onSuccess { pong ->
                    _clientState.update {
                        it.copy(
                            pingPassed = true,
                            verifiedServerLabel = "${pong.deviceName} (${pong.deviceType.labelEs})",
                            statusBanner = "✓ USB listo — el túnel responde (${pong.roundTripMs} ms). Ya puedes ejecutar la prueba.",
                            isErrorBanner = false
                        )
                    }
                    refreshMutualVerification()
                    recordConnectionAttempt(true, null)
                }
                .onFailure { err ->
                    _clientState.update {
                        it.copy(
                            pingPassed = false,
                            statusBanner = "No se pudo contactar el túnel en $target: ${err.message ?: "timeout"}. Verifica que la app de PC tenga el servidor iniciado y el túnel creado.",
                            isErrorBanner = true
                        )
                    }
                    recordConnectionAttempt(false, err.message ?: "timeout")
                }
        }
    }

    fun setupUsbAndroidToPc(serial: String) {
        val bridge = usbBridge ?: return
        val port = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
            ?: CremaProtocol.DEFAULT_HTTP_PORT
        viewModelScope.launch {
            bridge.setupReverseTunnel(serial, port)
        }
    }

    fun setupUsbPcToAndroid(serial: String) {
        val bridge = usbBridge ?: return
        val remotePort = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
            ?: CremaProtocol.DEFAULT_HTTP_PORT
        val localPort = if (serverState.value.isRunning && serverState.value.port == remotePort) {
            18765
        } else {
            remotePort
        }
        viewModelScope.launch {
            val res = bridge.setupForwardTunnel(serial, localPort = localPort, remotePort = remotePort)
            if (res.isSuccess) {
                updateTargetAddress("127.0.0.1:$localPort")
                _clientState.update {
                    it.copy(
                        statusBanner = "Túnel USB listo (PC → Android). Destino fijado en 127.0.0.1:$localPort.",
                        isErrorBanner = false
                    )
                }
            }
        }
    }

    fun clearUsbTunnels(serial: String) {
        val bridge = usbBridge ?: return
        viewModelScope.launch {
            bridge.clearTunnels(serial)
        }
    }

    /**
     * Asegura que el servidor local de la PC esté iniciado (puerto 8765 por defecto).
     * Solo aplica en escritorio (donde existe el puente USB).
     */
    private suspend fun ensureLocalServerStarted() {
        if (serverState.value.isRunning) return
        val parsedPort = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
            ?: CremaProtocol.DEFAULT_HTTP_PORT
        _portInput.value = parsedPort.toString()
        serverEngine.start(
            port = parsedPort,
            discoveryPort = CremaProtocol.DEFAULT_DISCOVERY_PORT,
            deviceName = _deviceNameInput.value,
            deviceType = platformInfo.deviceType,
            storageRoot = platformInfo.defaultStorageRoot
        )
    }

    /**
     * Configura automáticamente el puente USB desde la app de PC:
     * 1) Inicia el servidor local (para que el celular pueda llegar por el túnel).
     * 2) Detecta los dispositivos Android conectados por cable.
     * 3) Si hay un dispositivo autorizado y aún no hay túnel reverse, lo crea
     *    (Android → PC), de modo que el celular solo tenga que pulsar "Iniciar prueba".
     */
    private suspend fun ensureUsbPcReady() {
        val bridge = usbBridge ?: return
        ensureLocalServerStarted()
        bridge.refreshDevices()
        val current = bridge.state.value
        val authorized = current.devices.firstOrNull { it.state == "device" }
        if (authorized != null && current.activeReversePort == null) {
            val port = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
                ?: CremaProtocol.DEFAULT_HTTP_PORT
            bridge.setupReverseTunnel(authorized.serial, port)
        }
    }

    // --- MÓDULO ACTIVO DE PRUEBA: Intercambio de archivos e imágenes ---

    fun refreshMutualVerification() {
        val target = _clientState.value.targetAddress.trim()
        if (target.isEmpty()) return
        viewModelScope.launch {
            val result = runCatching { testTransferClient.checkMutualVerification(target) }
            result.onSuccess { st ->
                _clientState.update { cur ->
                    val remoteLabel = st.serverName?.takeIf { it.isNotBlank() }?.let { name ->
                        val type = st.serverDeviceType?.let { DeviceType.fromWire(it) }
                        if (type != null) "$name (${type.labelEs})" else name
                    }
                    val keepLabel = st.mutualVerified && remoteLabel != null && cur.verifiedServerLabel != null
                    if (cur.mutualVerified == st.mutualVerified && keepLabel) {
                        cur
                    } else {
                        cur.copy(
                            mutualVerified = st.mutualVerified,
                            verifiedServerLabel = if (st.mutualVerified) (remoteLabel ?: cur.verifiedServerLabel) else cur.verifiedServerLabel,
                            statusBanner = if (st.mutualVerified) {
                                "✓ Ambos lados verificados — ya puedes intercambiar imágenes y archivos."
                            } else {
                                "A la espera: el otro lado aún no completó su parte de la prueba."
                            },
                            isErrorBanner = !st.mutualVerified
                        )
                    }
                }
                if (st.mutualVerified) {
                    hasConnectedBefore = true
                }
            }.onFailure {
                _clientState.update { it.copy(mutualVerified = false) }
            }
            refreshBackgroundService()
        }
    }

    /**
     * Recuperación automática de conexión: si antes hubo una conexión verificada y
     * ahora se perdió, reintenta ping + paquete en silencio. Si una de las dos
     * partes vuelve a verificar, se re-habilita canTransferFiles.
     */
    fun autoRecoverConnection() {
        if (!hasConnectedBefore || autoRecoverRunning) return
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (target.isEmpty() || state.mutualVerified || state.isSending || state.isDiscovering || _autoTest.value.running) return

        autoRecoverRunning = true
        viewModelScope.launch {
            try {
                val pingOk = runCatching { clientTransport.ping(target) }.getOrNull() != null
                val ack = if (pingOk) {
                    runCatching {
                        clientTransport.sendTestPacket(
                            baseUrl = target,
                            senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                            senderDeviceType = platformInfo.deviceType,
                            message = "Recuperación automática de conexión",
                            payloadSizeBytes = 64
                        )
                    }.getOrNull()
                } else null
                val recovered = pingOk && ack != null && ack.verifiedSha256
                if (recovered) {
                    _clientState.update { it.copy(pingPassed = true, packetPassed = true) }
                    runCatching {
                        testTransferClient.reportVerification(
                            baseUrl = target,
                            senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                            senderDeviceType = platformInfo.deviceType.wireValue
                        )
                    }
                    refreshMutualVerification()
                }
            } finally {
                autoRecoverRunning = false
            }
        }
    }

    fun clearTransferHistory() {
        val cur = _clientState.value
        val idsToHide = buildSet {
            addAll(cur.clientTransferredFiles.map { it.id })
            addAll(cur.sentHistory.map { it.id })
            addAll((serverTransferBridge?.receivedFiles?.value ?: emptyList()).map { it.id })
        }
        _hiddenHistoryIds.update { it + idsToHide }
        _clientState.update {
            it.copy(
                clientTransferredFiles = emptyList(),
                sentHistory = emptyList(),
                statusBanner = "Historial de este dispositivo limpiado (${idsToHide.size} registros). Los archivos descargados se conservan.",
                isErrorBanner = false
            )
        }
    }

    /** Oculta un registro del historial de forma persistente. */
    fun removeFromHistory(recordId: String) {
        _hiddenHistoryIds.update { it + recordId }
    }

    /** Elimina físicamente el archivo (si existe) y lo oculta del historial. */
    fun deleteFileAndRemove(record: TransferredFileRecord) {
        var deleted = true
        record.savedPath?.let { path -> deleted = deleteSavedFile(path) }
        removeFromHistory(record.id)
        val title = if (deleted) "Archivo eliminado" else "No se pudo eliminar el archivo"
        notifyAndroid(title, record.filename)
    }

    fun rescanSharedFolder() {
        val found = mutableListOf<TransferredFileRecord>()
        when (platformInfo.deviceType) {
            DeviceType.WINDOWS_CEMU -> {
                found += scanExistingTransferFiles("${platformInfo.defaultStorageRoot}/test_transfers/received")
                found += scanExistingTransferFiles("${platformInfo.defaultStorageRoot}/test_transfers/downloaded")
            }
            else -> {
                found += scanExistingTransferFiles(getClientDownloadsDirectory())
            }
        }
        val existing = _clientState.value.clientTransferredFiles
        val existingPaths = existing.mapNotNull { it.savedPath }.toSet()
        val fresh = found.filter { it.savedPath == null || it.savedPath !in existingPaths }

        _clientState.update {
            it.copy(
                clientTransferredFiles = (fresh + existing).take(60),
                statusBanner = if (found.isEmpty()) {
                    "Rescaneo completado: no se encontraron archivos previos restaurables."
                } else {
                    "Rescaneo completado: se encontraron ${found.size} archivo(s) (${fresh.size} nuevos en el historial)."
                },
                isErrorBanner = false
            )
        }

        // Avisa al usuario cuántos elementos encontró al escanear la carpeta.
        val title = "Escaneo de carpeta"
        val message = if (found.isEmpty()) {
            "No se encontraron elementos en la carpeta de archivos recibidos."
        } else {
            "Se encontraron ${found.size} elemento(s) en la carpeta (${fresh.size} nuevo(s) en el historial)."
        }
        notifyAndroid(title, message)
        showDesktopNotification(title, message, onClick = { openTransfer() })

        refreshServerOutbox()
        refreshMutualVerification()
    }

    fun openSavesFolder(): Boolean {
        val path = if (platformInfo.deviceType == DeviceType.WINDOWS_CEMU) {
            "${platformInfo.defaultStorageRoot}/test_transfers/received"
        } else {
            getClientDownloadsDirectory()
        }
        val ok = openStorageFolder("archivos recibidos", path)
        val guidance = if (!ok && platformInfo.deviceType == DeviceType.ANDROID_CEMU) {
            " En Android búscala en la carpeta Descargas/CremaCloud."
        } else {
            ""
        }
        val message = if (ok) {
            "Abriendo carpeta de archivos recibidos: $path"
        } else {
            "No se pudo abrir la carpeta ($path).$guidance"
        }
        _clientState.update {
            it.copy(statusBanner = message, isErrorBanner = !ok)
        }
        return ok
    }

    fun pickAndUploadTestFileToServer() {
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (!state.canTransferFiles || target.isEmpty() || state.isTransferringFile) return

        viewModelScope.launch {
            _clientState.update { it.copy(isTransferringFile = true, transferBanner = "Seleccionando archivo...") }
            val picked = pickLocalTestFile()
            if (picked == null) {
                _clientState.update { it.copy(isTransferringFile = false, transferBanner = null) }
                return@launch
            }
            _clientState.update { it.copy(transferBanner = "Subiendo ${picked.filename} (${picked.bytes.size} B)...") }
            val result = runCatching {
                testTransferClient.uploadFile(
                    baseUrl = target,
                    senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                    senderDeviceType = platformInfo.deviceType.wireValue,
                    file = picked
                )
            }
            result.fold(
                onSuccess = { rec ->
                    _clientState.update {
                        it.copy(
                            isTransferringFile = false,
                            transferBanner = "Enviado '${rec.filename}' (${rec.sizeBytes} B, SHA-256 OK) al servidor.",
                            clientTransferredFiles = (listOf(rec) + it.clientTransferredFiles).take(30)
                        )
                    }
                },
                onFailure = { err ->
                    _clientState.update {
                        it.copy(
                            isTransferringFile = false,
                            transferBanner = "Error subiendo archivo: ${err.message ?: err::class.simpleName}"
                        )
                    }
                }
            )
        }
    }

    fun refreshServerOutbox() {
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (!state.canTransferFiles || target.isEmpty()) return

        viewModelScope.launch {
            val result = runCatching { testTransferClient.listOutbox(target) }
            result.onSuccess { list ->
                _clientState.update { it.copy(serverOutbox = list) }
            }
        }
    }

    fun downloadFromServerOutbox(item: OutboxFileSummary) {
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (!state.canTransferFiles || target.isEmpty() || state.isTransferringFile) return

        viewModelScope.launch {
            _clientState.update {
                it.copy(isTransferringFile = true, transferBanner = "Descargando ${item.filename}...")
            }
            val result = runCatching {
                testTransferClient.downloadOutboxFile(
                    baseUrl = target,
                    item = item,
                    targetDir = getClientDownloadsDirectory()
                )
            }
            result.fold(
                onSuccess = { rec ->
                    _clientState.update {
                        it.copy(
                            isTransferringFile = false,
                            transferBanner = if (platformInfo.deviceType == DeviceType.ANDROID_CEMU) {
                                val folder = _storageFolderLabel.value ?: "Descargas/CremaCloud"
                                "Descargado '${rec.filename}' → $folder (o toca «Abrir»)."
                            } else {
                                "Descargado '${rec.filename}' en ${rec.savedPath}"
                            },
                            clientTransferredFiles = (listOf(rec) + it.clientTransferredFiles).take(30)
                        )
                    }
                },
                onFailure = { err ->
                    _clientState.update {
                        it.copy(
                            isTransferringFile = false,
                            transferBanner = "Error descargando: ${err.message ?: err::class.simpleName}"
                        )
                    }
                }
            )
        }
    }

    fun pickAndStageServerFile() {
        val bridge = serverTransferBridge ?: return
        viewModelScope.launch {
            val picked = pickLocalTestFile() ?: return@launch
            bridge.stageFileForClients(picked)
        }
    }

    private val _screen =
        MutableStateFlow(StartupDestination.fromWire(loadPersistedStartupDestination()).toScreen())
    val screen: StateFlow<Screen> = _screen.asStateFlow()

    init {
        // Persiste los IDs ocultos del historial cada vez que cambian.
        viewModelScope.launch {
            _hiddenHistoryIds.collect { persistHiddenHistoryIds(it.toList()) }
        }
        if (_screen.value == Screen.LOCAL_USB) {
            useUsbLoopbackTarget()
            if (usbBridge != null) {
                viewModelScope.launch { ensureUsbPcReady() }
            }
        }
    }

    private fun StartupDestination.toScreen(): Screen = when (this) {
        StartupDestination.CLOUD -> Screen.CLOUD
        StartupDestination.USB -> Screen.LOCAL_USB
        StartupDestination.LAN -> Screen.LOCAL_LAN
        StartupDestination.DEFAULT -> Screen.MODE_SELECT
    }

    private val _autoTest = MutableStateFlow(AutoTestUiState())
    val autoTest: StateFlow<AutoTestUiState> = _autoTest.asStateFlow()

    fun runAutoTest() {
        if (_autoTest.value.running) return
        val state = _clientState.value
        val target = state.targetAddress.trim().ifEmpty { "127.0.0.1:${CremaProtocol.DEFAULT_HTTP_PORT}" }
        val steps = listOf("Ping inicial", "Paquete 64 B", "Paquete 4 KB", "Paquete 64 KB", "Ping final")

        viewModelScope.launch {
            _autoTest.value = AutoTestUiState(visible = true, running = true, steps = steps, currentStep = 0)
            _clientState.update { it.copy(isSending = true, statusBanner = "Prueba automática iniciada contra $target...", isErrorBanner = false) }

            val fail = { msg: String ->
                _autoTest.value = _autoTest.value.copy(running = false, success = false, error = msg)
                _clientState.update {
                    it.copy(
                        isSending = false,
                        pingPassed = false,
                        packetPassed = false,
                        verifiedServerLabel = null,
                        statusBanner = msg,
                        isErrorBanner = true
                    )
                }
                recordConnectionAttempt(false, msg)
            }
            val setStep = { i: Int -> _autoTest.value = _autoTest.value.copy(currentStep = i) }

            setStep(0)
            val ping1 = runCatching { clientTransport.ping(target) }
            if (ping1.isFailure) {
                fail("Timeout sin respuesta en el ping inicial ($target). Verifica que el servidor esté iniciado y que el túnel esté activo.")
                return@launch
            }
            _clientState.update { it.copy(statusBanner = "Ping inicial OK. Enviando paquetes de varios tamaños...") }

            val sizes = listOf(64, 4096, 65536)
            var ack: TestPacketAck? = null
            sizes.forEachIndexed { idx, s ->
                setStep(idx + 1)
                val res = runCatching {
                    clientTransport.sendTestPacket(
                        baseUrl = target,
                        senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                        senderDeviceType = platformInfo.deviceType,
                        message = "Prueba automática ($s B)",
                        payloadSizeBytes = s
                    )
                }
                val ackNow = res.getOrNull()
                if (ackNow == null || !ackNow.verifiedSha256) {
                    fail("La prueba falló con el paquete de $s B. Revisa el túnel.")
                    return@launch
                }
                ack = ackNow
                val record = SentPacketRecord(
                    id = ackNow.packetId,
                    targetUrl = target,
                    message = "Prueba automática ($s B)",
                    payloadSizeBytes = ackNow.payloadSizeBytes,
                    sha256 = "SHA-256 verificado",
                    success = true,
                    summary = "ACK de ${ackNow.serverName}",
                    roundTripMs = ackNow.roundTripMs,
                    timestamp = currentIsoTimestamp()
                )
                _clientState.update { it.copy(sentHistory = (listOf(record) + it.sentHistory).take(50)) }
            }

            setStep(4)
            val ping2 = runCatching { clientTransport.ping(target) }
            if (ping2.isFailure) {
                fail("El ping final falló: ${ping2.exceptionOrNull()?.message ?: "sin respuesta"}")
                return@launch
            }

            val serverLabel = ack?.let { "${it.serverName} (${it.serverDeviceType.labelEs})" } ?: target
            _autoTest.value = AutoTestUiState(visible = true, running = false, success = true, steps = steps, currentStep = steps.size)
            _clientState.update {
                it.copy(
                    isSending = false,
                    pingPassed = true,
                    packetPassed = true,
                    verifiedServerLabel = serverLabel,
                    statusBanner = "✓ Conexión verificada con $serverLabel: 2 pings + paquetes de 64 B, 4 KB y 64 KB correctos.",
                    isErrorBanner = false
                )
            }
            refreshServerOutbox()
            refreshMutualVerification()
            recordConnectionAttempt(true, null)

            // Avisa al otro lado que este dispositivo ya superó su prueba.
            // Si el resultado es positivo, el otro dispositivo puede empezar a compartir
            // sin necesidad de ejecutar su propia prueba.
            viewModelScope.launch {
                runCatching {
                    testTransferClient.reportVerification(
                        baseUrl = target,
                        senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                        senderDeviceType = platformInfo.deviceType.wireValue
                    )
                }
            }
        }
    }

    fun dismissAutoTest() {
        _autoTest.value = AutoTestUiState()
    }

    fun selectLocal() {
        _screen.value = Screen.LOCAL_TRANSPORT
    }

    fun selectCloud() {
        _screen.value = Screen.CLOUD
    }

    fun selectUsb() {
        useUsbLoopbackTarget()
        _screen.value = Screen.LOCAL_USB
        if (usbBridge != null) {
            viewModelScope.launch { ensureUsbPcReady() }
        }
    }

    fun selectLan() {
        _screen.value = Screen.LOCAL_LAN
    }

    private var transferReturnScreen: Screen = Screen.MODE_SELECT

    fun openTransfer() {
        transferReturnScreen = _screen.value
        _screen.value = Screen.TRANSFER
    }

    fun goBack() {
        _screen.value = when (_screen.value) {
            Screen.CLOUD, Screen.LOCAL_TRANSPORT, Screen.CONFIG -> Screen.MODE_SELECT
            Screen.COVERS -> Screen.CONFIG
            Screen.LOCAL_USB, Screen.LOCAL_LAN -> Screen.LOCAL_TRANSPORT
            Screen.TRANSFER -> transferReturnScreen
            else -> Screen.MODE_SELECT
        }
    }

    fun openConfig() {
        _screen.value = Screen.CONFIG
    }

    fun openCovers() {
        refreshDownloadedCovers()
        _screen.value = Screen.COVERS
    }

    override fun onCleared() {
        super.onCleared()
        // No detenemos el servidor al cerrar la app: si hay una conexión establecida,
        // el servicio en segundo plano mantiene el motor recibiendo archivos.
    }
}
