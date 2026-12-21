package com.cremacloud.ui

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.flow.first
import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.GameSystem
import com.cremacloud.core.coverMenuSystem
import com.cremacloud.core.GameTitle
import com.cremacloud.core.GameSeedCatalog
import com.cremacloud.core.CoverOption
import com.cremacloud.core.fetchExtendedCoverCatalog
import com.cremacloud.core.offlineCoverTitles
import com.cremacloud.core.isCoverCatalogReachable
import com.cremacloud.core.matchSaveCover
import com.cremacloud.core.DownloadedCover
import com.cremacloud.core.CoverBatchProgress
import com.cremacloud.core.CoverBatchResult
import com.cremacloud.core.CoverDownloadResult
import com.cremacloud.core.RemoteCoverOption
import com.cremacloud.core.downloadCoverOption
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
import com.cremacloud.core.downloadGameCoverVariants
import com.cremacloud.core.listDownloadedCovers
import com.cremacloud.core.deleteCoverFile
import com.cremacloud.core.deleteAllCovers
import com.cremacloud.core.setActiveCoverVariant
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
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.testtransfer.OutboxFileSummary
import com.cremacloud.testtransfer.TestTransferClientBridge
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.testtransfer.TransferHistory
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
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlin.time.TimeSource
import com.cremacloud.core.DockProbeStatus
import com.cremacloud.core.DockProbePhase
import com.cremacloud.core.USB_PC_REVERSE_DEVICE_PORT
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.coroutines.launch
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.runInterruptible
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

internal data class CoverKey(val system: GameSystem, val titleId: String)

internal fun coverKey(system: GameSystem, titleId: String) =
    CoverKey(system, titleId.trim().uppercase())

internal enum class CoverDownloadPhase { QUEUED, DOWNLOADING, FAILED }

internal data class CoverDownload(
    val title: GameTitle,
    val phase: CoverDownloadPhase,
    val error: String? = null,
    val isBatch: Boolean = false,
    val progress: CoverBatchProgress? = null
) {
    val isPending: Boolean get() = phase != CoverDownloadPhase.FAILED
}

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
    val transferProgress: Float = 0f,
    val downloadingFilename: String? = null,
    val serverOutbox: List<OutboxFileSummary> = emptyList(),
    val clientTransferredFiles: List<TransferredFileRecord> = emptyList(),
    val transferBanner: String? = null,
    val remoteDeviceType: DeviceType? = null,
    val remoteDeviceName: String? = null,
    val mutualVerified: Boolean = false,
    val dockProbe: DockProbeStatus? = null
) {
    val isConnectionVerified: Boolean get() = pingPassed && packetPassed
    // Con la verificación mutua basta: si un lado ya superó la prueba y lo reportó,
    // ambos lados quedan listos para compartir sin repetir la prueba.
    val canTransferFiles: Boolean get() = mutualVerified
}

enum class Screen {
    MODE_SELECT,
    CLOUD,
    GOOGLE_DRIVE,
    LOCAL_TRANSPORT,
    LOCAL_USB,
    LOCAL_LAN,
    TRANSFER,
    CONFIG,
    COVERS,
    SETTINGS,
    EMULATOR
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
    val error: String? = null,
    val noticeEligible: Boolean = false,
    val target: String? = null,
    val measurement: DockDeviceTestResult? = null
)

data class LastConnectionInfo(
    val transportLabel: String,
    val targetAddress: String,
    val success: Boolean,
    val timestamp: String,
    val detail: String?
)

internal data class ConnectionRecovery(
    val target: String,
    val peerName: String?,
    val retrying: Boolean = false
)

internal fun isUsbConnectionTarget(target: String): Boolean =
    target.substringAfter("://").substringBefore('/').let { address ->
        address == "::1" || address == "0:0:0:0:0:0:0:1" ||
            address == "localhost" || address.startsWith("localhost:") ||
            address == "127.0.0.1" || address.startsWith("127.0.0.1:") ||
            address == "[::1]" || address.startsWith("[::1]:")
    }

internal fun ClientUiState.forLan(): ClientUiState {
    val lanHistory = sentHistory.filterNot { isUsbConnectionTarget(it.targetUrl) }
    if (!isUsbConnectionTarget(targetAddress)) return copy(sentHistory = lanHistory)
    return copy(
        targetAddress = "",
        isSending = false,
        pingPassed = false,
        packetPassed = false,
        mutualVerified = false,
        remoteDeviceName = null,
        remoteDeviceType = null,
        verifiedServerLabel = null,
        statusBanner = null,
        isErrorBanner = false,
        sentHistory = lanHistory,
        serverOutbox = emptyList(),
        transferBanner = null
    )
}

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

    private val extendedCatalogs = mutableMapOf<GameSystem, List<GameTitle>>()
    private val catalogsLoading = mutableSetOf<GameSystem>()
    private val catalogsUnavailable = mutableSetOf<GameSystem>()
    private val _catalogLoading = MutableStateFlow(false)
    val catalogLoading = _catalogLoading.asStateFlow()
    private val _catalogUnavailable = MutableStateFlow(false)
    val catalogUnavailable = _catalogUnavailable.asStateFlow()

    private val _downloadedCovers = MutableStateFlow<List<DownloadedCover>>(emptyList())
    val downloadedCovers: StateFlow<List<DownloadedCover>> = _downloadedCovers.asStateFlow()

    /** Estado/mensaje de la última descarga de carátula (GameTDB). */
    private val _coverStatus = MutableStateFlow<String?>(null)
    val coverStatus: StateFlow<String?> = _coverStatus.asStateFlow()

    fun setCoversSystem(system: GameSystem) {
        _coversSystem.value = system.coverMenuSystem()
        searchCovers()
        refreshCoverCatalog()
    }

    fun updateCoversQuery(query: String) {
        _coversQuery.value = query
        searchCovers()
    }

    private fun searchCovers() {
        val query = _coversQuery.value.trim()
        val system = _coversSystem.value
        val official = (extendedCatalogs[system].orEmpty() + offlineCoverTitles(system))
            .distinctBy { GameSeedCatalog.coverCatalogId(system, it.titleId) }
        val names = official.associateBy { GameSeedCatalog.coverCatalogId(system, it.titleId) }
        val local = GameSeedCatalog.titlesFor(system).map { title ->
            val officialName = names[GameSeedCatalog.coverCatalogId(system, title.titleId)]?.name
            if (officialName == null) title else title.copy(name = officialName)
        }
        val matches = (local + offlineCoverTitles(system) + official)
            .filter { GameSeedCatalog.matches(it, query) }
            .distinctBy { GameSeedCatalog.coverCatalogId(system, it.titleId) }
        _coversResults.value = if (matches.isEmpty() && GameSeedCatalog.looksLikeCode(query)) {
            listOf(GameTitle(query.uppercase(), query.uppercase(), system))
        } else matches
        _catalogLoading.value = system in catalogsLoading
        _catalogUnavailable.value = system in catalogsUnavailable
    }

    fun refreshCoverCatalog() {
        val system = _coversSystem.value
        if (system in extendedCatalogs || !catalogsLoading.add(system)) return
        catalogsUnavailable.remove(system)
        searchCovers()
        viewModelScope.launch {
            try {
                val titles = runInterruptible(Dispatchers.IO) { fetchExtendedCoverCatalog(system) }
                if (titles.isEmpty()) catalogsUnavailable.add(system) else extendedCatalogs[system] = titles
            } finally {
                catalogsLoading.remove(system)
                searchCovers()
            }
        }
    }

    internal suspend fun checkCoverCatalogConnection(system: GameSystem): Boolean =
        runInterruptible(Dispatchers.IO) { isCoverCatalogReachable(system) }

    private val coverFilesMutex = Mutex()
    private val automaticCoverAttempts = mutableSetOf<CoverKey>()
    private val _coverDownloads = MutableStateFlow<Map<CoverKey, CoverDownload>>(emptyMap())
    internal val coverDownloads = _coverDownloads.asStateFlow()
    private val _coverAlternatives = MutableStateFlow<Map<Pair<CoverKey, CoverOption>, GameTitle>>(emptyMap())
    internal val coverAlternatives = _coverAlternatives.asStateFlow()
    internal val smartCoverDownload = smartCoverDownloadPreference
        .stateIn(viewModelScope, SharingStarted.Eagerly, false)

    internal fun setSmartCoverDownload(enabled: Boolean) {
        viewModelScope.launch { persistSmartCoverDownload(enabled) }
    }

    private fun scanSavesForCovers() {
        if (!smartCoverDownload.value) return
        viewModelScope.launch {
            val files = withContext(Dispatchers.IO) { scanStoredTransfers() }
            downloadCoversForSaves(files.map { it.filename })
        }
    }

    internal suspend fun downloadCoversForSaves(filenames: List<String>) {
        if (!smartCoverDownload.value || filenames.isEmpty()) return
        val catalog = GameSystem.entries.flatMap { system ->
            GameSeedCatalog.titlesFor(system) + offlineCoverTitles(system) + extendedCatalogs[system].orEmpty()
        }
        val matches = withContext(Dispatchers.Default) { filenames.mapNotNull { matchSaveCover(it, catalog) } }
        if (matches.isEmpty() || !smartCoverDownload.value) return
        val queued = coverFilesMutex.withLock {
            if (!smartCoverDownload.value) return@withLock emptyMap()
            reloadCoverFiles()
            val existing = (_downloadedCovers.value.map { coverKey(it.system, it.titleId) } +
                _coverDownloads.value.filterValues { it.isPending }.keys)
                .map { it.system to GameSeedCatalog.coverCatalogId(it.system, it.titleId) }.toSet()
            matches.mapNotNull { title ->
                val normalized = GameSeedCatalog.coverCatalogId(title.system, title.titleId)
                val key = coverKey(title.system, normalized)
                if ((title.system to normalized) in existing || !automaticCoverAttempts.add(key)) null
                else coverKey(title.system, title.titleId) to CoverDownload(title, CoverDownloadPhase.QUEUED)
            }.toMap().also { pending -> _coverDownloads.update { it + pending } }
        }
        for (key in queued.keys) fetchQueuedCover(key, automatic = true)
    }

    fun refreshDownloadedCovers() {
        viewModelScope.launch {
            coverFilesMutex.withLock { reloadCoverFiles() }
        }
    }

    private suspend fun reloadCoverFiles() {
        _downloadedCovers.value = withContext(Dispatchers.IO) { listDownloadedCovers() }
    }

    fun downloadCover(title: GameTitle) = queueCover(title, isBatch = false)

    internal fun downloadCoverVariants(title: GameTitle) = queueCover(title, isBatch = true)

    internal suspend fun downloadCoverAlternative(title: GameTitle, option: RemoteCoverOption): String? =
        viewModelScope.async {
            val key = coverKey(title.system, title.titleId)
            val operation = key to option.option
            if (operation in _coverAlternatives.value) return@async "Esta alternativa ya se está descargando."
            _coverAlternatives.update { it + (operation to title) }
            try {
                coverFilesMutex.withLock {
                    val cover = _downloadedCovers.value.firstOrNull { coverKey(it.system, it.titleId) == key }
                        ?: return@withLock "La carátula ya no está guardada."
                    val error = withContext(Dispatchers.IO) {
                        downloadCoverOption(title.copy(titleId = cover.titleId), option)
                    }
                    if (error == null) reloadCoverFiles()
                    error
                }
            } finally {
                _coverAlternatives.update { it - operation }
            }
        }.await()

    private fun queueCover(title: GameTitle, isBatch: Boolean) {
        viewModelScope.launch {
            val key = coverKey(title.system, title.titleId)
            if (_coverDownloads.value[key]?.isPending == true) return@launch
            _coverDownloads.update {
                it + (key to CoverDownload(title, CoverDownloadPhase.QUEUED, isBatch = isBatch))
            }
            fetchQueuedCover(key)
        }
    }

    private suspend fun fetchQueuedCover(key: CoverKey, automatic: Boolean = false): Boolean = coverFilesMutex.withLock {
        if (automatic && !smartCoverDownload.value) {
            _coverDownloads.update { it - key }
            automaticCoverAttempts.remove(coverKey(key.system, GameSeedCatalog.coverCatalogId(key.system, key.titleId)))
            return@withLock false
        }
        val queued = _coverDownloads.value.getValue(key)
        val title = queued.title
        _coverDownloads.update { it + (key to queued.copy(phase = CoverDownloadPhase.DOWNLOADING)) }
        val existing = _downloadedCovers.value.firstOrNull { coverKey(it.system, it.titleId) == key }
        val titleId = existing?.titleId ?: title.titleId
        if (queued.isBatch) return@withLock fetchCoverVariants(key, queued, title.copy(titleId = titleId))

        val result = withContext(Dispatchers.IO) {
            try {
                downloadGameCover(title.system, titleId, title.name)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                CoverDownloadResult(false, "Ocurrió un error al descargar la carátula.")
            }
        }
        val savedPath = result.savedPath
        if (result.ok && savedPath != null) {
            _downloadedCovers.value = withContext(Dispatchers.IO) { listDownloadedCovers() }
            _coverDownloads.update { it - key }
            true
        } else {
            _coverDownloads.update {
                it + (key to queued.copy(phase = CoverDownloadPhase.FAILED, error = result.message))
            }
            false
        }
    }

    private suspend fun fetchCoverVariants(key: CoverKey, queued: CoverDownload, title: GameTitle): Boolean {
        val result = withContext(Dispatchers.IO) {
            try {
                var displayed = 0
                downloadGameCoverVariants(title) { progress ->
                    coroutineContext.ensureActive()
                    if (progress.saved > displayed) {
                        _downloadedCovers.value = listDownloadedCovers()
                        displayed = progress.saved
                    }
                    _coverDownloads.update { downloads ->
                        val current = downloads.getValue(key)
                        downloads + (key to current.copy(progress = progress))
                    }
                }
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                CoverBatchResult(0, "Ocurrió un error al descargar el lote.")
            }
        }
        reloadCoverFiles()
        val error = result.error
        if (error == null) {
            _coverDownloads.update { it - key }
            _coverStatus.value = if (result.saved == 0) {
                "${title.name} · Las variantes disponibles ya estaban guardadas."
            } else {
                "${title.name} · Nuevas variantes guardadas: ${result.saved}."
            }
        } else {
            _coverDownloads.update { downloads ->
                downloads + (key to queued.copy(phase = CoverDownloadPhase.FAILED, error = error))
            }
        }
        return error == null
    }

    fun downloadMultipleCovers(titles: List<GameTitle>) {
        viewModelScope.launch {
            val pending = titles
                .associateBy { coverKey(it.system, it.titleId) }
                .filterKeys { _coverDownloads.value[it]?.isPending != true }
                .mapValues { CoverDownload(it.value, CoverDownloadPhase.QUEUED) }
            if (pending.isEmpty()) return@launch
            _coverStatus.value = "Iniciando descarga de ${pending.size} carátula(s)..."
            _coverDownloads.update { it + pending }
            var finished = 0
            for (key in pending.keys) {
                if (fetchQueuedCover(key)) finished++
            }
            _coverStatus.value = "Descarga completada: $finished de ${pending.size} carátula(s) descargadas."
        }
    }

    fun deleteCover(cover: DownloadedCover) {
        viewModelScope.launch {
            coverFilesMutex.withLock {
                val deleted = withContext(Dispatchers.IO) { deleteCoverFile(cover.titleId, cover.system) }
                _coverStatus.value = if (deleted) {
                    "Carátula de ${cover.name ?: cover.titleId} eliminada."
                } else {
                    "No se pudo eliminar la carátula de ${cover.titleId}."
                }
                reloadCoverFiles()
            }
        }
    }

    fun deleteCovers(covers: List<DownloadedCover>) {
        viewModelScope.launch {
            coverFilesMutex.withLock {
                var count = 0
                for (cover in covers) {
                    val deleted = withContext(Dispatchers.IO) { deleteCoverFile(cover.titleId, cover.system) }
                    if (deleted) count++
                }
                _coverStatus.value = "Se eliminaron $count carátula(s)."
                reloadCoverFiles()
            }
        }
    }

    fun deleteAllCoversFor(system: GameSystem) {
        viewModelScope.launch {
            coverFilesMutex.withLock {
                if (_coverDownloads.value.any { (key, value) -> key.system == system && value.isPending }) {
                    return@withLock
                }
                val n = withContext(Dispatchers.IO) { deleteAllCovers(system) }
                _coverStatus.value = "Se eliminaron $n carátulas de ${system.labelEs}."
                reloadCoverFiles()
            }
        }
    }

    fun changeActiveCover(system: GameSystem, titleId: String, variantPath: String?) {
        viewModelScope.launch {
            coverFilesMutex.withLock {
                val updated = withContext(Dispatchers.IO) { setActiveCoverVariant(system, titleId, variantPath) }
                if (updated) {
                    _coverStatus.value = "Carátula principal actualizada para $titleId."
                    reloadCoverFiles()
                } else {
                    _coverStatus.value = "No se pudo cambiar la carátula."
                }
            }
        }
    }

    private val serverTransferBridge = serverEngine.testTransferServerBridge()

    private val baseServerReceivedFiles: StateFlow<List<TransferredFileRecord>> =
        serverTransferBridge?.receivedFiles ?: MutableStateFlow(emptyList())

    val serverReceivedFiles: StateFlow<List<TransferredFileRecord>> =
        combine(baseServerReceivedFiles, _hiddenHistoryIds) { files, hidden ->
            if (hidden.isEmpty()) files else files.filter { it.id !in hidden }
        }.stateIn(viewModelScope, SharingStarted.Eagerly, emptyList())

    private val _incomingFiles = MutableStateFlow<List<TransferredFileRecord>>(emptyList())
    val incomingFiles: StateFlow<List<TransferredFileRecord>> = _incomingFiles.asStateFlow()

    fun dismissIncoming(recordId: String, reject: Boolean = false) {
        _incomingFiles.update { files -> files.filterNot { it.id == recordId } }
        if (reject) removeFromHistory(recordId)
    }

    fun dismissAllIncoming() {
        _incomingFiles.value = emptyList()
    }

    val serverOutboxFiles: StateFlow<List<OutboxFileSummary>> =
        serverTransferBridge?.outboxFiles ?: MutableStateFlow(emptyList())

    val transferHistory = TransferHistory.records

    private val _deviceNameInput = MutableStateFlow(loadPersistedDeviceName() ?: platformInfo.defaultDeviceName)
    val deviceNameInput: StateFlow<String> = _deviceNameInput.asStateFlow()

    private val _startupDestination =
        MutableStateFlow(StartupDestination.fromWire(loadPersistedStartupDestination()))
    val startupDestination: StateFlow<StartupDestination> = _startupDestination.asStateFlow()

    fun setStartupDestination(destination: StartupDestination) {
        _startupDestination.value = destination
        persistStartupDestination(destination.wireValue)
    }

    private fun isLocalIdentity(target: String, name: String?, type: DeviceType?): Boolean {
        val local = serverState.value
        if (!local.isRunning || type != platformInfo.deviceType ||
            name?.trim()?.equals(local.deviceName, ignoreCase = true) != true
        ) return false
        val authority = target.substringAfter("://").substringBefore('/').trimEnd('/')
        val host = authority.substringBeforeLast(':', authority)
        val port = authority.substringAfterLast(':', "").toIntOrNull() ?: CremaProtocol.DEFAULT_HTTP_PORT
        return port == local.port && (host in local.localAddresses ||
            host == "127.0.0.1" || host.equals("localhost", ignoreCase = true) || host == "[::1]")
    }

    private val _portInput = MutableStateFlow(CremaProtocol.DEFAULT_HTTP_PORT.toString())
    val portInput: StateFlow<String> = _portInput.asStateFlow()

    private val _clientState = MutableStateFlow(
        ClientUiState(targetAddress = "")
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
        serverEngine.updateDeviceName(name.ifBlank { platformInfo.defaultDeviceName })
    }

    fun updatePortInput(port: String) {
        _portInput.value = port.filter { it.isDigit() }.take(5)
    }

    fun refreshLocalIps() {
        serverEngine.refreshLocalAddresses()
    }

    fun toggleServer() {
        manuallyDisconnected = false
        viewModelScope.launch {
            if (serverState.value.isRunning) {
                val peers = serverEngine.verifiedPeers.value.filter { it.isReady }
                peers.forEach {
                    if (serverEngine.closePeer(it.peerIp))
                        announceDisconnect(it.peerName, it.peerDeviceType, isUsbConnectionTarget(it.peerIp), true)
                }
                if (peers.isNotEmpty()) delay(1_450)
                if (peers.any { isUsbConnectionTarget(it.peerIp) }) closeOwnedUsbTunnels()
                serverEngine.stop()
                refreshBackgroundService()
                return@launch
            }
            val requested = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
                ?: CremaProtocol.DEFAULT_HTTP_PORT
            var port = requested
            var started = false
            for (attempt in 0..19) {
                _portInput.value = port.toString()
                serverEngine.start(
                    port = port,
                    discoveryPort = CremaProtocol.DEFAULT_DISCOVERY_PORT,
                    deviceName = _deviceNameInput.value,
                    deviceType = platformInfo.deviceType,
                    storageRoot = platformInfo.defaultStorageRoot
                )
                if (serverState.value.isRunning) {
                    if (port != requested) {
                        _clientState.update {
                            it.copy(
                                statusBanner = "El puerto $requested estaba en uso. Servidor LAN iniciado en el puerto $port.",
                                isErrorBanner = false
                            )
                        }
                    }
                    started = true
                    break
                }
                port = (port % 65535) + 1
                if (port == requested) break
            }
            if (!started) {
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
        val client = _clientState.value
        val target = client.targetAddress.takeIf { !manuallyDisconnected && client.canTransferFiles }.orEmpty()
        val active = serverEngine.state.value.isRunning || target.isNotEmpty()
        SharedServerBridge.lastTargetUrl = target
        val serviceState = active to target
        if (backgroundServiceState == serviceState) return
        backgroundServiceState = serviceState
        if (active) startBackgroundService() else stopBackgroundService()
    }

    fun clearReceivedPackets() {
        serverEngine.clearPackets()
    }

    fun updateTargetAddress(address: String) {
        manuallyDisconnected = false
        if (_clientState.value.targetAddress == address) return
        _connectionRecovery.value = null
        hasConnectedBefore = false
        connectionRevision++
        _pendingReceive.value = null
        _clientState.update {
            it.copy(
                targetAddress = address,
                isSending = false,
                isTransferringFile = false,
                downloadingFilename = null,
                pingPassed = false,
                packetPassed = false,
                mutualVerified = false,
                dockProbe = null,
                verifiedServerLabel = null,
                remoteDeviceType = null,
                remoteDeviceName = null,
                serverOutbox = emptyList(),
                transferBanner = null,
                statusBanner = null,
                isErrorBanner = false
            )
        }
        _autoTest.value = AutoTestUiState()
        refreshBackgroundService()
    }

    fun useUsbLoopbackTarget() {
        if (_clientState.value.let { isUsbConnectionTarget(it.targetAddress) && (it.isConnectionVerified || it.canTransferFiles) }) return
        val port = usbState.value.activeForwardLocalPort ?: if (platformInfo.deviceType.isAndroid)
            USB_PC_REVERSE_DEVICE_PORT else CremaProtocol.DEFAULT_HTTP_PORT
        updateTargetAddress("127.0.0.1:$port")
        _clientState.update {
            it.copy(
                statusBanner = "Destino configurado para cable USB (127.0.0.1:$port). Activa el túnel USB en la PC.",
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
        connectLan(server.baseUrl)
    }

    private val lanSearchVisible = MutableStateFlow(false)

    private fun liveLanBranches(): List<LanBranch> =
        lanBranches(_clientState.value.forLan(), serverEngine.verifiedPeers.value, serverEngine.state.value.isRunning)

    private val lanChecks by lazy { LanCheckCoordinator(viewModelScope) }

    internal val lanConnections by lazy {
        combine(clientState, verifiedPeers, serverState, lanSearchVisible, lanChecks.checks) {
                client, peers, server, searching, checks ->
            val linked = lanBranches(client.forLan(), peers, server.isRunning)
            LanConnectionSnapshot(
                linked, client.discoveredServers.filterNot { isUsbConnectionTarget(it.baseUrl) },
                searching, linked.associate { it.key to presentLanCheck(checks[it.key], it.sharedProbe) }
            )
        }.stateIn(viewModelScope, SharingStarted.Eagerly, LanConnectionSnapshot()).also { state ->
            viewModelScope.launch { state.collect { connected -> lanChecks.retain(connected.linked.map { it.key }.toSet()) } }
        }
    }

    private var lanBatch: Job? = null

    internal val lanActions by lazy {
        LanConnectionActions(
            connect = ::connectLan, connectFound = ::acceptDiscoveredServer,
            discover = ::discoverLanServers, cancelDiscovery = ::cancelLanDiscovery,
            toggleServer = ::toggleServer, disconnect = { closeDockConnection(it) },
            probeMany = { branches ->
                if (lanBatch?.isActive != true) lanBatch = viewModelScope.launch {
                    branches.distinctBy { it.key }.forEach { probeLanBranch(it) }
                }
            },
            cancelProbes = {
                lanBatch?.cancel()
                lanBatch = null
                viewModelScope.launch { lanChecks.cancel() }
            }
        )
    }

    private fun connectLan(address: String) {
        val target = address.trim()
        if (target.isBlank() || isUsbConnectionTarget(target) || _clientState.value.isSending) return
        cancelLanDiscovery()
        updateTargetAddress(target)
        runConnectionTest(automaticUsb = false, lanOnly = true)
    }

    private suspend fun probeLanBranch(branch: LanBranch): DockDeviceTestResult {
        val current = liveLanBranches().firstOrNull { it.key == branch.key } ?: return DockDeviceTestResult.Unavailable
        val target = current.probeTarget ?: return DockDeviceTestResult.Unavailable
        return lanChecks.request(current.key, current.sharedProbe, isLive = {
            liveLanBranches().any { it.key == current.key && it.probeTarget == target }
        }) {
            testVerifiedDeviceLink(DockDevice(target, current.name, usb = false, active = true,
                type = current.type, testable = true))
        }
    }

    private var lanDiscovery: Job? = null
    private var lanDiscoverySequence = 0

    fun cancelLanDiscovery() {
        lanSearchVisible.value = false
        lanDiscoverySequence++
        lanDiscovery?.cancel()
        lanDiscovery = null
        _clientState.update { it.copy(isDiscovering = false) }
    }

    fun discoverLanServers() {
        lanSearchVisible.value = true
        if (_clientState.value.isDiscovering) return
        val sequence = ++lanDiscoverySequence
        lanDiscovery = viewModelScope.launch {
            _clientState.update {
                it.copy(
                    isDiscovering = true,
                    discoveredServers = emptyList(),
                    statusBanner = "Buscando servidores Crema Cloud en la red local...",
                    isErrorBanner = false
                )
            }
            val result = runCatching {
                clientTransport.discoverServers(
                    discoveryPort = CremaProtocol.DEFAULT_DISCOVERY_PORT,
                    timeoutMs = 1400
                ).filterNot { isLocalIdentity(it.baseUrl, it.deviceName, it.deviceType) }
            }
            ensureActive()
            if (sequence != lanDiscoverySequence) return@launch
            result.fold(
                onSuccess = { servers ->
                    val banner = if (servers.isEmpty()) {
                        "No encontré otros dispositivos. Abre Cream Cloud en el otro equipo, activa su servidor LAN y comprueba que ambos estén en la misma red."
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

    private suspend fun publishRemoteDockProbe(target: String, status: DockProbeStatus): Boolean =
        try {
            withTimeoutOrNull(850L) {
                testTransferClient.publishDockProbe(target, _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                    platformInfo.deviceType.wireValue, status)
            } == true
        } catch (cancelled: CancellationException) { throw cancelled }
        catch (_: Exception) { false }

    private fun newProbeRequest() = kotlin.random.Random.nextLong().toString()

    private suspend fun awaitPeerDockProbe(target: String): DockDeviceTestResult {
        val existing = serverEngine.verifiedPeers.value.firstOrNull { it.peerIp == target && it.isReady }
            ?: return DockDeviceTestResult.Unavailable
        val pending = existing.dockProbe?.takeIf { it.phase == DockProbePhase.RUNNING }
        val requestId = if (pending != null) pending.requestId else newProbeRequest()
        val opened = pending == null && serverEngine.publishDockProbe(
            target, DockProbeStatus(DockProbePhase.RUNNING, measureHere = true, requestId = requestId))
        if (pending == null && !opened) return DockDeviceTestResult.Unavailable
        var result: DockDeviceTestResult = DockDeviceTestResult.Unavailable
        try {
            val state = withTimeoutOrNull(8_000L) {
                serverEngine.verifiedPeers.first { rows ->
                    val now = rows.firstOrNull { it.peerIp == target && it.isReady && it.verifiedAt == existing.verifiedAt }
                    now?.dockProbe?.let { it.requestId == requestId && it.phase == DockProbePhase.RUNNING } != true
                }
            }
            result = if (state == null) DockDeviceTestResult.TimedOut else state
                .firstOrNull { it.peerIp == target && it.isReady && it.verifiedAt == existing.verifiedAt }
                ?.dockProbe?.takeIf { it.requestId == requestId }?.toTestResult() ?: DockDeviceTestResult.Unavailable
            return result
        } finally {
            if (opened) serverEngine.publishDockProbe(target, result.toDockProbe().copy(requestId = requestId))
        }
    }

    internal suspend fun testDockDevice(device: DockDevice): DockDeviceTestResult {
        if (device.usb) return testVerifiedDeviceLink(device)
        val branch = liveLanBranches().firstOrNull { it.probeTarget == device.address && it.type == device.type }
            ?: return DockDeviceTestResult.Unavailable
        return probeLanBranch(branch)
    }

    private suspend fun testVerifiedDeviceLink(device: DockDevice): DockDeviceTestResult {
        if (!device.testable) return DockDeviceTestResult.Unavailable
        val target = device.address
        val outgoing = _clientState.value.let { it.targetAddress.trim() == target && it.canTransferFiles }
        if (!outgoing) return awaitPeerDockProbe(target)
        val requestId = newProbeRequest()
        val started = TimeSource.Monotonic.markNow()
        var result: DockDeviceTestResult = DockDeviceTestResult.Unavailable
        try {
            publishRemoteDockProbe(target, DockProbeStatus(DockProbePhase.RUNNING, requestId = requestId))
            result = withTimeoutOrNull(5_800L) {
                dockDeviceTestResult(List(3) { probeVerifiedLink(target, device.usb) })
            } ?: DockDeviceTestResult.TimedOut
            delay((DockTestDisplayMs - started.elapsedNow().inWholeMilliseconds).coerceAtLeast(0L))
        } finally {
            if (_clientState.value.targetAddress.trim() == target && _clientState.value.canTransferFiles) {
                val report = result.toDockProbe().copy(requestId = requestId)
                _clientState.update { it.copy(dockProbe = report) }
                viewModelScope.launch { publishRemoteDockProbe(target, report) }
            }
        }
        if (result == DockDeviceTestResult.Unavailable || result == DockDeviceTestResult.NoResponse ||
            result == DockDeviceTestResult.TimedOut) {
            val reciprocal = serverEngine.verifiedPeers.value.singleOrNull {
                it.isReady && it.peerDeviceType == device.type && it.peerDeviceType.displayName(it.peerName) == device.name &&
                    isUsbConnectionTarget(it.peerIp) == device.usb
            }
            if (reciprocal != null) return awaitPeerDockProbe(reciprocal.peerIp)
        }
        return result
    }

    private var assistedProbe: Pair<String, String?>? = null
    private fun receiveDockProbe(target: String, status: DockProbeStatus?) {
        val current = _clientState.value
        val session = target to status?.requestId
        val alreadyMeasured = status?.phase == DockProbePhase.RUNNING && assistedProbe == session &&
            current.dockProbe?.let { it.requestId == status.requestId && it.phase != DockProbePhase.RUNNING } == true
        if (!alreadyMeasured && status != null)
            _clientState.update { if (it.targetAddress == target) it.copy(dockProbe = status) else it }
        if (status?.measureHere != true) {
            if (status?.phase != DockProbePhase.RUNNING) assistedProbe = null
            return
        }
        if (status.phase != DockProbePhase.RUNNING || assistedProbe == session) return
        assistedProbe = session
        val revision = connectionRevision
        viewModelScope.launch {
            val started = TimeSource.Monotonic.markNow()
            val result = withTimeoutOrNull(4_900L) {
                dockDeviceTestResult(List(3) { probeVerifiedLink(target, isUsbConnectionTarget(target)) })
            } ?: DockDeviceTestResult.TimedOut
            delay((DockTestDisplayMs - started.elapsedNow().inWholeMilliseconds).coerceAtLeast(0L))
            if (revision == connectionRevision && _clientState.value.targetAddress == target && _clientState.value.canTransferFiles) {
                val report = result.toDockProbe().copy(requestId = status.requestId)
                _clientState.update { it.copy(dockProbe = report) }
                repeat(2) {
                    if (publishRemoteDockProbe(target, report)) return@launch
                    delay(160)
                }
            }
        }
    }

    private suspend fun probeVerifiedLink(target: String, usb: Boolean): LanProbeResult {
        fun isActive(state: ClientUiState): Boolean = if (!usb) activeLanProbeTarget(state) == target else
            isUsbConnectionTarget(target) && state.targetAddress.trim() == target &&
                state.canTransferFiles && state.verifiedServerLabel != null && state.remoteDeviceType != null
        val before = _clientState.value
        if (!isActive(before)) return LanProbeResult.Unavailable
        val revision = connectionRevision
        val pong = try {
            withTimeoutOrNull(2_000L) { clientTransport.pingForQuality(target) }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (_: Exception) {
            null
        }
        if (revision != connectionRevision || !isActive(_clientState.value))
            return LanProbeResult.Unavailable
        if (pong == null) return LanProbeResult.NoResponse
        if (pong.deviceType != before.remoteDeviceType ||
            (if (usb && before.remoteDeviceName != null) pong.deviceName != before.remoteDeviceName
                else pong.deviceType.displayName(pong.deviceName) != before.verifiedServerLabel)) return LanProbeResult.Unavailable
        return LanProbeResult.Measured(pong.roundTripMs.coerceAtLeast(0L))
    }

    fun pingTarget() {
        val target = _clientState.value.targetAddress.trim()
        if (target.isEmpty() || _clientState.value.isSending ||
            (_screen.value == Screen.LOCAL_LAN && isUsbConnectionTarget(target))) return
        manuallyDisconnected = false
        val revision = connectionRevision
        viewModelScope.launch {
            _clientState.update {
                it.copy(
                    isSending = true,
                    statusBanner = "Haciendo ping a $target...",
                    isErrorBanner = false
                )
            }
            val result = runCatching { clientTransport.ping(target) }
            if (revision != connectionRevision) return@launch
            result.fold(
                onSuccess = { pong ->
                    if (isLocalIdentity(target, pong.deviceName, pong.deviceType)) {
                        _clientState.update {
                            it.copy(isSending = false, pingPassed = false, packetPassed = false, mutualVerified = false,
                                verifiedServerLabel = null,
                                remoteDeviceType = null,
                                remoteDeviceName = null,
                                statusBanner = "El destino apunta a este dispositivo. Selecciona el equipo remoto.",
                                isErrorBanner = true)
                        }
                        return@fold
                    }
                    _clientState.update {
                        it.copy(
                            isSending = false,
                            pingPassed = true,
                            verifiedServerLabel = pong.deviceType.displayName(pong.deviceName),
                            remoteDeviceType = pong.deviceType,
                            remoteDeviceName = pong.deviceName,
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
        if (target.isEmpty() || state.isSending ||
            (_screen.value == Screen.LOCAL_LAN && isUsbConnectionTarget(target))) return
        val message = state.packetMessage.trim().ifEmpty { "Paquete de prueba Crema Cloud" }

        val revision = connectionRevision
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
            if (revision != connectionRevision) return@launch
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
    private val _connectionRecovery = MutableStateFlow<ConnectionRecovery?>(null)
    internal val connectionRecovery = _connectionRecovery.asStateFlow()

    @Volatile
    private var hasConnectedBefore = false
    @Volatile
    private var autoRecoverRunning = false
    @Volatile
    private var manuallyDisconnected = false
    private var connectionRevision = 0
    private var verificationPollRunning = false
    private var backgroundServiceState: Pair<Boolean, String>? = null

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

    private val _appearanceReady = MutableStateFlow(false)
    val appearanceReady: StateFlow<Boolean> = _appearanceReady.asStateFlow()

    /** Tema de la interfaz seleccionado (persistido vía DataStore). */
    private val _currentTheme = MutableStateFlow(CremaAppTheme.WIIU_CLASICO)
    val currentTheme: StateFlow<CremaAppTheme> = _currentTheme.asStateFlow()

    /** Estilo de botones (Sólido / Frutiger Aero), persistido. */
    private val _buttonStyle = MutableStateFlow(ButtonStyle.SOLIDO)
    val buttonStyle: StateFlow<ButtonStyle> = _buttonStyle.asStateFlow()

    internal fun applyAppearance(theme: CremaAppTheme, style: ButtonStyle) {
        if (theme == _currentTheme.value && style == _buttonStyle.value) return
        _currentTheme.value = theme
        _buttonStyle.value = style
        viewModelScope.launch { persistAppearance(theme, style) }
    }

    /** Modo privado (Ocultar IPs por defecto para streaming). */
    private val _privateMode = MutableStateFlow(false)
    val privateMode: StateFlow<Boolean> = _privateMode.asStateFlow()

    fun setPrivateMode(enabled: Boolean) {
        _privateMode.value = enabled
        viewModelScope.launch { persistPrivateMode(enabled) }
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

    internal fun applyCompletedSetup(choices: SetupChoices) {
        _currentTheme.value = choices.theme
        _buttonStyle.value = choices.style
        _storageFolderLabel.value = getConfiguredStorageFolderLabel()
        openHome()
        scanSavesForCovers()
    }

    fun pickStorageFolder() {
        pickStorageFolderForApp { ok, label ->
            if (ok) {
                _storageFolderLabel.value = label
                scanSavesForCovers()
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

    private fun resetClientConnection(message: String) {
        _clientState.update {
            it.copy(
                pingPassed = false,
                packetPassed = false,
                isSending = false,
                isTransferringFile = false,
                downloadingFilename = null,
                verifiedServerLabel = null,
                remoteDeviceType = null,
                remoteDeviceName = null,
                serverOutbox = emptyList(),
                transferBanner = null,
                mutualVerified = false,
                dockProbe = null,
                statusBanner = message,
                isErrorBanner = false
            )
        }
        _pendingReceive.value = null
        if (_autoTest.value.running) _autoTest.update { it.copy(running = false, success = false, error = message) }
        refreshBackgroundService()
    }

    private val _lastDisconnected = MutableStateFlow<DisconnectedDevice?>(null)
    internal val lastDisconnected = _lastDisconnected.asStateFlow()
    private var disconnectSequence = 0L
    private var lastDisconnectAt: TimeSource.Monotonic.ValueTimeMark? = null
    private var closingDockLink = false

    private fun announceDisconnect(name: String, type: DeviceType?, usb: Boolean, intentional: Boolean) {
        val label = name.replace(Regex("[\\r\\n]+"), " ").trim().take(120).ifBlank { "Otro dispositivo" }
        val previous = _lastDisconnected.value
        if (previous?.name == label && previous.type == type && previous.usb == usb &&
            (lastDisconnectAt?.elapsedNow()?.inWholeMilliseconds ?: Long.MAX_VALUE) < 2_000L) return
        lastDisconnectAt = TimeSource.Monotonic.markNow()
        val event = DisconnectedDevice(++disconnectSequence, label, type, usb, intentional)
        _lastDisconnected.value = event
        viewModelScope.launch {
            recordDeviceDisconnect(event)
            notifyAndroid("Dispositivo desconectado", event.message, event.type)
            showDesktopNotification("Dispositivo desconectado", event.message, null)
        }
    }

    private suspend fun closeOwnedUsbTunnels(serial: String? = null) {
        val bridge = usbBridge ?: return
        val state = bridge.state.value
        listOfNotNull(state.activeForwardSerial, state.activeReverseSerial).distinct()
            .filter { serial == null || it == serial }
            .forEach { bridge.clearTunnels(it) }
    }

    private fun clearClosedClientConnection() {
        manuallyDisconnected = true
        _connectionRecovery.value = null
        connectionRevision++
        hasConnectedBefore = false
        resetClientConnection("Dispositivo desconectado.")
        _autoTest.value = AutoTestUiState()
    }

    fun finalizeConnection() {
        val client = _clientState.value
        val target = client.targetAddress.trim().takeIf { client.canTransferFiles || client.isConnectionVerified }
            ?: serverEngine.verifiedPeers.value.firstOrNull { it.isReady }?.peerIp
        if (!target.isNullOrBlank()) closeDockConnection(target)
    }

    internal fun closeDockConnection(address: String, serial: String? = null) =
        closeDockLinks(isUsbConnectionTarget(address), address, serial)

    internal fun closeAllDockConnections(usb: Boolean) = closeDockLinks(usb)

    private fun closeDockLinks(usb: Boolean, onlyAddress: String? = null, serial: String? = null) {
        if (closingDockLink) return
        val client = _clientState.value
        val plan = planDockClosure(client, serverEngine.verifiedPeers.value, usb, onlyAddress)
        val bridgeState = usbState.value
        val ownsUsb = usb && (bridgeState.activeForwardSerial != null || bridgeState.activeReverseSerial != null)
        if (plan.outgoing == null && plan.incoming.isEmpty() && (!ownsUsb || onlyAddress != null)) return
        closingDockLink = true
        if (plan.outgoing != null) clearClosedClientConnection()
        else if (usb && !client.canTransferFiles && !client.isConnectionVerified) manuallyDisconnected = true

        val directName = client.verifiedServerLabel ?: client.remoteDeviceName
        if (plan.outgoing != null) announceDisconnect(directName.orEmpty(), client.remoteDeviceType, usb, true)
        plan.incoming.filterNot {
            plan.outgoing != null && it.peerDeviceType == client.remoteDeviceType &&
                it.peerDeviceType.displayName(it.peerName) == directName
        }.forEach { announceDisconnect(it.peerName, it.peerDeviceType, usb, true) }
        viewModelScope.launch {
            try {
                val published = plan.incoming.map { serverEngine.closePeer(it.peerIp) }.any { it }
                val delivered = plan.outgoing?.let { address ->
                    try { withTimeoutOrNull(1_100L) { testTransferClient.notifyDisconnect(address) } == true }
                    catch (cancelled: CancellationException) { throw cancelled }
                    catch (_: Exception) { false }
                } ?: false
                // Give connected clients a heartbeat to read the close before the cable route is removed.
                if (usb && published && (!delivered || plan.incoming.size > 1)) delay(1_450)
                if (usb) {
                    if (onlyAddress == null) closeOwnedUsbTunnels()
                    else {
                        val mappedSerials = if (serial != null) listOf(serial) else listOfNotNull(
                            bridgeState.activeForwardSerial.takeIf { plan.outgoing != null },
                            bridgeState.activeReverseSerial.takeIf { plan.incoming.isNotEmpty() }
                        ).distinct()
                        mappedSerials.forEach { closeOwnedUsbTunnels(it) }
                    }
                }
            } finally {
                closingDockLink = false
                refreshBackgroundService()
            }
        }
    }

    fun refreshUsbDevices() {
        val bridge = usbBridge ?: return
        viewModelScope.launch {
            bridge.refreshDevices()
        }
    }

    fun reconnectUsb() {
        manuallyDisconnected = false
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
            bridge.setupReverseTunnel(serial, port, USB_PC_REVERSE_DEVICE_PORT)
        }
    }

    fun setupUsbPcToAndroid(serial: String) = configurePcUsb(serial, testAfter = false)

    fun testDetectedUsbDevice(serial: String) {
        val attached = usbState.value.devices.filter { it.state == "device" && com.cremacloud.core.isPhysicalUsbSerial(it.serial) }
        if (attached.none { it.serial == serial }) return
        val peer = serverEngine.verifiedPeers.value.singleOrNull {
            it.isReady && isUsbConnectionTarget(it.peerIp) && it.peerDeviceType.isAndroid
        }
        if (attached.size == 1 && peer != null && !_clientState.value.canTransferFiles && !_autoTest.value.running) {
            viewModelScope.launch {
                _autoTest.value = AutoTestUiState(visible = true, running = true, target = peer.peerIp)
                val result = testDockDevice(DockDevice(peer.peerIp, peer.peerName, usb = true, active = true,
                    type = peer.peerDeviceType, testable = true))
                _autoTest.value = AutoTestUiState(visible = true, success = result is DockDeviceTestResult.Measured,
                    target = peer.peerIp, measurement = result)
            }
        } else configurePcUsb(serial, testAfter = true)
    }

    private fun configurePcUsb(serial: String, testAfter: Boolean) {
        val bridge = usbBridge ?: return
        val remotePort = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
            ?: CremaProtocol.DEFAULT_HTTP_PORT
        val localPort = if (remotePort == 18765) 18767 else 18765
        viewModelScope.launch {
            ensureLocalServerStarted()
            if (bridge.state.value.activeReversePort == null)
                bridge.setupReverseTunnel(serial, serverEngine.state.value.port, USB_PC_REVERSE_DEVICE_PORT)
            val res = bridge.setupForwardTunnel(serial, localPort = localPort, remotePort = remotePort)
            if (res.isSuccess) {
                updateTargetAddress("127.0.0.1:$localPort")
                _clientState.update {
                    it.copy(
                        statusBanner = "Túnel USB listo (PC → Android). Destino fijado en 127.0.0.1:$localPort.",
                        isErrorBanner = false
                    )
                }
                if (testAfter) runAutoTest()
            }
        }
    }

    fun clearUsbTunnels(serial: String) {
        val owner = usbState.value
        if (serial != owner.activeForwardSerial && serial != owner.activeReverseSerial) return
        val client = _clientState.value
        val target = client.targetAddress.trim().takeIf {
            isUsbConnectionTarget(it) && (client.canTransferFiles || client.isConnectionVerified)
        } ?: serverEngine.verifiedPeers.value.firstOrNull { it.isReady && isUsbConnectionTarget(it.peerIp) }?.peerIp
        if (target != null) closeDockConnection(target, serial)
        else viewModelScope.launch { closeOwnedUsbTunnels(serial) }
    }

    /**
     * Asegura que el servidor local de la PC esté iniciado (puerto 8765 por defecto).
     * Solo aplica en escritorio (donde existe el puente USB).
     */
    private val localServerStartMutex = Mutex()

    private suspend fun ensureLocalServerStarted() = localServerStartMutex.withLock {
        if (serverState.value.isRunning) return@withLock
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
        val authorized = current.devices.firstOrNull { it.state == "device" && com.cremacloud.core.isPhysicalUsbSerial(it.serial) }
        if (authorized != null && current.activeReversePort == null) {
            val port = _portInput.value.toIntOrNull()?.takeIf { it in 1024..65535 }
                ?: CremaProtocol.DEFAULT_HTTP_PORT
            bridge.setupReverseTunnel(authorized.serial, port, USB_PC_REVERSE_DEVICE_PORT)
        }
    }

    // --- MÓDULO ACTIVO DE PRUEBA: Intercambio de archivos e imágenes ---

    private var workspaceUsbTick = 0
    internal fun refreshWorkspaceUsb() {
        if (++workspaceUsbTick % 5 != 1 || manuallyDisconnected) return
        val bridge = usbBridge
        if (bridge != null) {
            if (!bridge.state.value.isBusy && (bridge.state.value.adbAvailable || _screen.value == Screen.LOCAL_USB))
                viewModelScope.launch { bridge.refreshDevices() }
            return
        }
        val before = _clientState.value
        if (!platformInfo.deviceType.isAndroid || before.canTransferFiles || before.isConnectionVerified ||
            before.isSending || before.isTransferringFile || before.isDiscovering ||
            (before.targetAddress.isNotBlank() && !isUsbConnectionTarget(before.targetAddress))) return
        val revision = connectionRevision
        viewModelScope.launch {
            for (port in listOf(USB_PC_REVERSE_DEVICE_PORT, CremaProtocol.DEFAULT_HTTP_PORT)) {
                val target = "127.0.0.1:$port"
                val pong = try { withTimeoutOrNull(480L) { clientTransport.pingForQuality(target) } }
                catch (cancelled: CancellationException) { throw cancelled }
                catch (_: Exception) { null }
                if (revision != connectionRevision || manuallyDisconnected) return@launch
                if (pong?.deviceType != DeviceType.WINDOWS_CEMU) continue
                updateTargetAddress(target)
                runConnectionTest(automaticUsb = true)
                break
            }
        }
    }

    fun refreshMutualVerification() {
        if (manuallyDisconnected || verificationPollRunning) return
        val target = _clientState.value.targetAddress.trim()
        if (target.isEmpty()) return
        if (platformInfo.deviceType.isAndroid && !isUsbConnectionTarget(target) &&
            !_clientState.value.isConnectionVerified && !_clientState.value.canTransferFiles) return
        val revision = connectionRevision
        verificationPollRunning = true
        viewModelScope.launch {
            try {
                val status = runCatching { testTransferClient.checkMutualVerification(target) }.getOrNull()
                if (revision != connectionRevision || manuallyDisconnected) return@launch
                val current = _clientState.value
                val type = status?.serverDeviceType?.let { DeviceType.fromWire(it) }
                val isSelf = isLocalIdentity(target, status?.serverName, type)
                if (status?.closedByServer == true && !isSelf && (current.mutualVerified || current.isConnectionVerified)) {
                    val usb = isUsbConnectionTarget(target)
                    announceDisconnect(current.verifiedServerLabel ?: status.serverName.orEmpty(), current.remoteDeviceType ?: type, usb, true)
                    clearClosedClientConnection()
                    if (usb) closeOwnedUsbTunnels()
                    return@launch
                }
                if (status?.mutualVerified != true || isSelf) {
                    if (current.mutualVerified || current.isConnectionVerified) {
                        if (!isSelf) announceDisconnect(current.verifiedServerLabel ?: current.remoteDeviceName.orEmpty(),
                            current.remoteDeviceType, isUsbConnectionTarget(target), false)
                        connectionRevision++
                        _connectionRecovery.value = ConnectionRecovery(target, current.verifiedServerLabel)
                        resetClientConnection("Se perdió la conexión con el otro dispositivo.")
                    }
                    return@launch
                }
                val label = status.serverName?.takeIf { it.isNotBlank() }?.let { name ->
                    type?.displayName(name) ?: name
                }
                _clientState.update {
                    if (it.mutualVerified && (label == null || label == it.verifiedServerLabel) &&
                        (type == null || type == it.remoteDeviceType)) it
                    else it.copy(
                        mutualVerified = true,
                        verifiedServerLabel = label ?: it.verifiedServerLabel,
                        remoteDeviceType = type ?: it.remoteDeviceType,
                        remoteDeviceName = status.serverName ?: it.remoteDeviceName,
                        statusBanner = "Conexión lista para transferir.",
                        isErrorBanner = false
                    )
                }
                hasConnectedBefore = true
                _connectionRecovery.value = null
                receiveDockProbe(target, status.dockProbe)
                refreshBackgroundService()
            } finally {
                verificationPollRunning = false
            }
        }
    }

    /**
     * Recuperación automática de conexión: si antes hubo una conexión verificada y
     * ahora se perdió, reintenta ping + paquete en silencio. Si una de las dos
     * partes vuelve a verificar, se re-habilita canTransferFiles.
     */
    fun autoRecoverConnection() {
        if (platformInfo.deviceType.isAndroid && !isUsbConnectionTarget(_clientState.value.targetAddress)) return
        recoverClientConnection(prepareUsb = false)
    }

    fun resumeConnection() = recoverClientConnection(prepareUsb = true)

    private fun recoverClientConnection(prepareUsb: Boolean) {
        if (manuallyDisconnected || (!hasConnectedBefore && _connectionRecovery.value == null)) return
        if (autoRecoverRunning) {
            if (prepareUsb) _connectionRecovery.update { it?.copy(retrying = true) }
            return
        }
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (target.isEmpty() || state.mutualVerified || state.isSending || state.isDiscovering || _autoTest.value.running) return

        val revision = connectionRevision
        autoRecoverRunning = true
        if (prepareUsb) _connectionRecovery.update { it?.copy(retrying = true) }
        viewModelScope.launch {
            try {
                if (prepareUsb && isUsbConnectionTarget(target)) ensureUsbPcReady()
                val ping = runCatching { clientTransport.ping(target) }.getOrNull()
                if (revision != connectionRevision || manuallyDisconnected) return@launch
                val pingOk = ping != null && !isLocalIdentity(target, ping.deviceName, ping.deviceType)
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
                if (recovered && revision == connectionRevision && !manuallyDisconnected) {
                    val peer = requireNotNull(ping)
                    _clientState.update {
                        it.copy(
                            pingPassed = true,
                            packetPassed = true,
                            verifiedServerLabel = peer.deviceType.displayName(peer.deviceName),
                            remoteDeviceType = peer.deviceType,
                            remoteDeviceName = peer.deviceName,
                            statusBanner = "Conexión recuperada.",
                            isErrorBanner = false
                        )
                    }
                    _connectionRecovery.value = null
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
                if (revision == connectionRevision) _connectionRecovery.update { it?.copy(retrying = false) }
            }
        }
    }

    internal fun clearTransferHistory(backupIds: List<String> = emptyList()) {
        val cur = _clientState.value
        val idsToHide = buildSet {
            addAll(transferHistory.value.map { it.id })
            addAll(backupIds)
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

    private fun scanStoredTransfers(): List<TransferredFileRecord> =
        if (platformInfo.deviceType == DeviceType.WINDOWS_CEMU) {
            scanExistingTransferFiles("${platformInfo.defaultStorageRoot}/test_transfers/received") +
                scanExistingTransferFiles("${platformInfo.defaultStorageRoot}/test_transfers/downloaded")
        } else {
            scanExistingTransferFiles(getClientDownloadsDirectory())
        }

    fun rescanSharedFolder() {
        viewModelScope.launch {
            val found = withContext(Dispatchers.IO) { scanStoredTransfers() }
            val savedPaths = transferHistory.value.mapNotNull { it.savedPath }.toSet()
            found.filterNot { it.savedPath in savedPaths }.forEach { TransferHistory.record(it) }
            updateAfterRescan(found)
        }
    }

    private fun updateAfterRescan(found: List<TransferredFileRecord>) {
        viewModelScope.launch { downloadCoversForSaves(found.map { it.filename }) }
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
        val guidance = if (!ok && platformInfo.deviceType.isAndroid) {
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

    private val _lanDownloadSample = MutableStateFlow<com.cremacloud.core.TransferSample?>(null)
    internal val lanDownloadSample = _lanDownloadSample.asStateFlow()
    private val _lanUploadActivity = MutableStateFlow<DockTransferActivity?>(null)
    internal val lanUploadActivity = _lanUploadActivity.asStateFlow()

    private suspend fun uploadWithDock(
        baseUrl: String, senderName: String, senderDeviceType: String, file: PickedTestFile
    ): TransferredFileRecord {
        val destination = _clientState.value.takeIf { it.targetAddress.trim() == baseUrl }
            ?.verifiedServerLabel?.takeIf { it.isNotBlank() }
            ?: if (directWiiUFromHost() == baseUrl) "Wii U" else "Equipo conectado"
        val link = if (isUsbConnectionTarget(baseUrl)) "USB" else "LAN"
        val activity = DockTransferActivity(file.filename, "Este dispositivo", hideLanAddresses(destination), link, "Enviando")
        _lanUploadActivity.value = activity
        try {
            return testTransferClient.uploadFile(baseUrl, senderName, senderDeviceType, file) { sample ->
                _lanUploadActivity.update { current ->
                    if (current?.key == activity.key) current.copy(
                        sample = sample, status = if (sample.fraction == 1f) "Esperando confirmación" else "Enviando"
                    ) else current
                }
            }
        } finally {
            _lanUploadActivity.update { current -> if (current?.key == activity.key) null else current }
        }
    }

    private fun directWiiUFromHost(): String? =
        verifiedPeers.value.filter { it.isReady }.singleOrNull()
            ?.takeIf { it.peerDeviceType == DeviceType.WIIU_APP }
            ?.let { "http://${it.peerIp}:8765" }

    internal suspend fun sendReceivedBackup(file: PickedTestFile) {
        val state = _clientState.value
        check(!state.isTransferringFile) { "Espera a que termine la transferencia anterior." }
        val target = state.targetAddress.trim().takeIf { state.canTransferFiles && it.isNotEmpty() }
            ?: directWiiUFromHost()
        if (target == null) {
            val bridge = serverTransferBridge
            check(bridge != null && serverState.value.isRunning && verifiedPeers.value.any { it.isReady }) {
                "Verifica el enlace con el dispositivo antes de enviar."
            }
            withContext(Dispatchers.IO) { bridge.stageFileForClients(file) }
            _clientState.update { it.copy(transferBanner = "Respaldo disponible para recibir.") }
            return
        }
        val receipt = uploadWithDock(
            target, _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
            platformInfo.deviceType.wireValue, file
        )
        check(receipt.sha256Valid) { "El receptor no pudo verificar el respaldo." }
        TransferHistory.record(receipt)
        _clientState.update { it.copy(clientTransferredFiles = (listOf(receipt) + it.clientTransferredFiles).take(30)) }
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
                uploadWithDock(
                    baseUrl = target,
                    senderName = _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                    senderDeviceType = platformInfo.deviceType.wireValue,
                    file = picked
                ).copy(peerDeviceType = state.remoteDeviceType?.wireValue, peerDeviceName = state.remoteDeviceName)
            }
            result.fold(
                onSuccess = { rec ->
                    TransferHistory.record(rec)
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

    private var refreshingOutbox = false

    fun refreshServerOutbox() {
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (!state.canTransferFiles || target.isEmpty() || refreshingOutbox) return

        val revision = connectionRevision
        refreshingOutbox = true
        viewModelScope.launch {
            try {
                val list = runCatching { testTransferClient.listOutbox(target) }.getOrNull() ?: return@launch
                if (revision == connectionRevision) _clientState.update { it.copy(serverOutbox = list) }
            } finally {
                refreshingOutbox = false
            }
        }
    }

    fun downloadFromServerOutbox(item: OutboxFileSummary) {
        val state = _clientState.value
        val target = state.targetAddress.trim()
        if (!state.canTransferFiles || target.isEmpty() || state.isTransferringFile) return

        val revision = connectionRevision
        _lanDownloadSample.value = null
        _clientState.update {
            it.copy(
                isTransferringFile = true,
                downloadingFilename = item.filename,
                transferBanner = "Descargando ${item.filename}..."
            )
        }
        viewModelScope.launch {
            val result = runCatching {
                testTransferClient.downloadOutboxFile(
                    baseUrl = target,
                    item = item,
                    targetDir = getClientDownloadsDirectory(),
                    onProgress = { sample -> if (revision == connectionRevision) _lanDownloadSample.value = sample }
                ).copy(peerDeviceType = state.remoteDeviceType?.wireValue, peerDeviceName = state.remoteDeviceName)
            }
            result.getOrNull()?.let { TransferHistory.record(it) }
            if (revision != connectionRevision) return@launch
            _lanDownloadSample.value = null
            result.fold(
                onSuccess = { rec ->
                    _clientState.update {
                        it.copy(
                            isTransferringFile = false,
                            downloadingFilename = null,
                            transferBanner = if (platformInfo.deviceType.isAndroid) {
                                val folder = _storageFolderLabel.value ?: "Descargas/CremaCloud"
                                "Descargado '${rec.filename}' → $folder (o toca «Abrir»)."
                            } else {
                                "Descargado '${rec.filename}' en ${rec.savedPath}"
                            },
                            clientTransferredFiles = (listOf(rec) + it.clientTransferredFiles.filterNot { old ->
                                old.id == rec.id && old.peerName == rec.peerName
                            }).take(30)
                        )
                    }
                    viewModelScope.launch { downloadCoversForSaves(listOf(rec.filename)) }
                },
                onFailure = { err ->
                    _clientState.update {
                        it.copy(
                            isTransferringFile = false,
                            downloadingFilename = null,
                            transferBanner = "Error descargando: ${err.message ?: err::class.simpleName}"
                        )
                    }
                }
            )
        }
    }

    fun pickAndStageServerFile() {
        val bridge = serverTransferBridge ?: return
        if (_clientState.value.isTransferringFile || !serverState.value.isRunning ||
            verifiedPeers.value.none { it.isReady }) return
        _clientState.update { it.copy(isTransferringFile = true, transferBanner = null) }
        viewModelScope.launch {
            try {
                val picked = pickLocalTestFile() ?: return@launch
                check(serverState.value.isRunning) { "El servidor se detuvo." }
                val wiiu = directWiiUFromHost()
                if (wiiu == null) withContext(Dispatchers.IO) { bridge.stageFileForClients(picked) }
                else {
                    val receipt = uploadWithDock(
                        wiiu, _deviceNameInput.value.ifBlank { platformInfo.defaultDeviceName },
                        platformInfo.deviceType.wireValue, picked
                    )
                    check(receipt.sha256Valid) { "La Wii U no confirmó el archivo." }
                    TransferHistory.record(receipt)
                    _clientState.update { it.copy(clientTransferredFiles = (listOf(receipt) + it.clientTransferredFiles).take(30)) }
                }
                _clientState.update { it.copy(transferBanner = "Compartido: ${picked.filename}.") }
            } catch (cancelled: kotlinx.coroutines.CancellationException) {
                throw cancelled
            } catch (failure: Exception) {
                _clientState.update { it.copy(transferBanner = "No se pudo compartir: ${failure.message.orEmpty()}") }
            } finally {
                _clientState.update { it.copy(isTransferringFile = false) }
            }
        }
    }

    private val _screen =
        MutableStateFlow(Screen.MODE_SELECT)
    val screen: StateFlow<Screen> = _screen.asStateFlow()

    private val _autoTest = MutableStateFlow(AutoTestUiState())
    val autoTest: StateFlow<AutoTestUiState> = _autoTest.asStateFlow()

    init {
        viewModelScope.launch { TransferHistory.restore { scanStoredTransfers() } }
        viewModelScope.launch {
            try {
                val (theme, style) = loadPersistedAppearance()
                _currentTheme.value = theme
                _buttonStyle.value = style
                _privateMode.value = privateModePreference.first()
            } catch (cancelled: kotlinx.coroutines.CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                // Se usan los valores predeterminados si falla la lectura.
            }
            _appearanceReady.value = true
        }
        viewModelScope.launch {
            smartCoverDownload.collect { enabled ->
                if (enabled) scanSavesForCovers()
            }
        }
        viewModelScope.launch {
            val knownIds = mutableSetOf<String>()
            serverReceivedFiles.collect { records ->
                val visibleIds = records.mapTo(mutableSetOf()) { it.id }
                val newFiles = records.asReversed().filter {
                    it.direction == TransferDirection.RECEIVED_FROM_CLIENT && knownIds.add(it.id)
                }
                _incomingFiles.update { queue -> queue.filter { it.id in visibleIds } + newFiles }
                if (newFiles.isNotEmpty()) {
                    viewModelScope.launch { downloadCoversForSaves(newFiles.map { it.filename }) }
                }
                newFiles.forEach {
                    notifyArrivalVibration()
                    showDesktopNotification(
                        title = "Archivo recibido",
                        message = "${it.filename} · ${it.peerDeviceName ?: "Otro dispositivo"}",
                        onClick = ::openTransfer
                    )
                }
            }
        }
        viewModelScope.launch {
            serverEngine.peerDisconnects?.collect { event ->
                val peer = event.peer
                val usb = isUsbConnectionTarget(peer.peerIp)
                val current = _clientState.value
                val samePeer = current.remoteDeviceType == peer.peerDeviceType &&
                    current.verifiedServerLabel == peer.peerDeviceType.displayName(peer.peerName) &&
                    isUsbConnectionTarget(current.targetAddress) == usb
                announceDisconnect(peer.peerName, peer.peerDeviceType, usb, event.intentional)
                if (samePeer && event.intentional) clearClosedClientConnection()
                if (usb && event.intentional) {
                    manuallyDisconnected = true
                    closeOwnedUsbTunnels()
                }
            }
        }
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

    fun runAutoTest() = runConnectionTest(automaticUsb = false)

    private fun runConnectionTest(automaticUsb: Boolean, lanOnly: Boolean = false) {
        manuallyDisconnected = false
        if (_autoTest.value.running) return
        val state = _clientState.value
        val address = state.targetAddress.trim()
        val lan = lanOnly || (!automaticUsb && _screen.value == Screen.LOCAL_LAN)
        if (lan && (address.isBlank() || isUsbConnectionTarget(address))) {
            _clientState.update { it.copy(statusBanner = "Selecciona un dispositivo LAN o escribe su IP.", isErrorBanner = true) }
            return
        }
        val target = address.ifEmpty { "127.0.0.1:${CremaProtocol.DEFAULT_HTTP_PORT}" }
        val usb = isUsbConnectionTarget(target)
        val steps = listOf("Ping inicial", "Paquete 64 B", "Paquete 4 KB", "Paquete 64 KB", "Ping final")
        val detectedBeforeTest = state.remoteDeviceType != null ||
            state.discoveredServers.any { it.baseUrl == target || it.host == target } ||
            (usb && usbState.value.devices.any { it.state == "device" && com.cremacloud.core.isPhysicalUsbSerial(it.serial) })

        val revision = connectionRevision
        viewModelScope.launch {
            val started = TimeSource.Monotonic.markNow()
            val samples = mutableListOf<LanProbeResult>()
            _autoTest.value = AutoTestUiState(visible = true, running = true, steps = steps, currentStep = 0,
                noticeEligible = detectedBeforeTest, target = target)
            _clientState.update { it.copy(isSending = true, statusBanner = "Prueba automática iniciada contra $target...", isErrorBanner = false) }

            val fail = { msg: String ->
                _autoTest.value = _autoTest.value.copy(running = false, success = false, error = msg)
                _clientState.update {
                    it.copy(
                        isSending = false,
                        pingPassed = false,
                        packetPassed = false,
                        verifiedServerLabel = null,
                        remoteDeviceType = null,
                        remoteDeviceName = null,
                        statusBanner = msg,
                        isErrorBanner = true
                    )
                }
                recordConnectionAttempt(false, msg)
            }
            val setStep = { i: Int -> _autoTest.value = _autoTest.value.copy(currentStep = i) }

            setStep(0)
            val ping1 = runCatching { clientTransport.ping(target) }
            if (revision != connectionRevision) return@launch
            if (ping1.isFailure) {
                fail(if (usb) "Sin respuesta en $target. Comprueba el servidor y el túnel USB."
                else "Sin respuesta en $target. Comprueba el servidor y que ambos equipos estén en la misma red.")
                return@launch
            }
            val remote = ping1.getOrThrow()
            samples += LanProbeResult.Measured(remote.roundTripMs)
            if (isLocalIdentity(target, remote.deviceName, remote.deviceType) ||
                (usb && if (platformInfo.deviceType.isAndroid) remote.deviceType != DeviceType.WINDOWS_CEMU
                    else !remote.deviceType.isAndroid)) {
                fail(if (usb) "El destino apunta a este dispositivo. Comprueba la dirección del túnel USB."
                else "El destino apunta a este dispositivo. Selecciona otro equipo en la red.")
                return@launch
            }
            _autoTest.update { it.copy(noticeEligible = true) }
            _clientState.update { it.copy(statusBanner = "Ping inicial OK. Enviando paquetes de varios tamaños...") }

            val sizes = listOf(64, 4096, 65536)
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
                if (revision != connectionRevision) return@launch
                if (ackNow == null || !ackNow.verifiedSha256) {
                    fail(if (usb) "Falló el paquete de $s B. Revisa el túnel USB."
                    else "Falló el paquete de $s B. Comprueba la conexión LAN y vuelve a probar.")
                    return@launch
                }
                samples += LanProbeResult.Measured(ackNow.roundTripMs)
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
            if (revision != connectionRevision) return@launch
            if (ping2.isFailure) {
                fail("El ping final falló: ${ping2.exceptionOrNull()?.message ?: "sin respuesta"}")
                return@launch
            }

            val finalPing = ping2.getOrThrow()
            if (finalPing.deviceName != remote.deviceName || finalPing.deviceType != remote.deviceType) {
                fail("El equipo cambió durante la prueba.")
                return@launch
            }
            samples += LanProbeResult.Measured(finalPing.roundTripMs)
            if (usb) delay((DockTestDisplayMs - started.elapsedNow().inWholeMilliseconds).coerceAtLeast(0L))
            if (revision != connectionRevision) return@launch
            val measurement = dockDeviceTestResult(samples)
            val serverLabel = remote.deviceType.displayName(remote.deviceName)
            _autoTest.value = AutoTestUiState(visible = true, running = false, success = true, steps = steps,
                currentStep = steps.size, target = target, measurement = measurement)
            _clientState.update {
                it.copy(
                    isSending = false,
                    pingPassed = true,
                    packetPassed = true,
                    verifiedServerLabel = serverLabel,
                    dockProbe = measurement.toDockProbe(),
                    remoteDeviceType = remote.deviceType,
                    remoteDeviceName = remote.deviceName,
                    statusBanner = "✓ Conexión verificada con $serverLabel: 2 pings + paquetes de 64 B, 4 KB y 64 KB correctos.",
                    isErrorBanner = false
                )
            }
            refreshServerOutbox()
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
                if (revision == connectionRevision) {
                    publishRemoteDockProbe(target, measurement.toDockProbe())
                    refreshMutualVerification()
                }
            }
        }
    }

    fun dismissAutoTest() {
        _autoTest.value = AutoTestUiState()
    }

    fun openHome() {
        _screen.value = Screen.MODE_SELECT
    }

    fun selectLocal() {
        _screen.value = Screen.LOCAL_TRANSPORT
    }

    fun selectCloud() {
        _screen.value = Screen.CLOUD
    }

    private var driveReturnScreen = Screen.CLOUD

    fun selectGoogleDrive() {
        if (_screen.value == Screen.GOOGLE_DRIVE) return
        driveReturnScreen = _screen.value
        _screen.value = Screen.GOOGLE_DRIVE
    }

    fun selectUsb() {
        connectionReturnScreen = Screen.LOCAL_TRANSPORT
        manuallyDisconnected = false
        useUsbLoopbackTarget()
        _screen.value = Screen.LOCAL_USB
        if (usbBridge != null) {
            viewModelScope.launch { ensureUsbPcReady() }
        }
    }

    fun selectLan() {
        connectionReturnScreen = Screen.LOCAL_TRANSPORT
        manuallyDisconnected = false
        prepareLanEntry()
        _screen.value = Screen.LOCAL_LAN
    }

    private fun prepareLanEntry() {
        val client = _clientState.value
        if (isUsbConnectionTarget(client.targetAddress) && !client.canTransferFiles && !client.isSending) {
            updateTargetAddress("")
        }
    }

    private var transferReturnScreen: Screen = Screen.MODE_SELECT

    fun openTransfer() {
        if (_screen.value == Screen.TRANSFER) return
        transferReturnScreen = _screen.value
        _screen.value = Screen.TRANSFER
    }

    fun goBack() {
        _screen.value = when (_screen.value) {
            Screen.CLOUD, Screen.LOCAL_TRANSPORT, Screen.CONFIG -> Screen.MODE_SELECT
            Screen.GOOGLE_DRIVE -> driveReturnScreen
            Screen.COVERS -> coverReturnScreen
            Screen.SETTINGS -> Screen.CONFIG
            Screen.EMULATOR -> emulatorReturnScreen
            Screen.LOCAL_USB, Screen.LOCAL_LAN -> connectionReturnScreen
            Screen.TRANSFER -> transferReturnScreen
            else -> Screen.MODE_SELECT
        }
    }

    private var emulatorReturnScreen: Screen = Screen.CONFIG

    fun openEmulator() {
        val current = _screen.value
        if (current == Screen.EMULATOR) return
        emulatorReturnScreen = when (current) {
            Screen.MODE_SELECT, Screen.CONFIG -> Screen.CONFIG
            else -> current
        }
        _screen.value = Screen.EMULATOR
    }

    fun openConfig() {
        _screen.value = Screen.CONFIG
    }

    fun openSettings() {
        _screen.value = Screen.SETTINGS
    }

    private var coverReturnScreen = Screen.CONFIG

    fun openCovers(system: GameSystem? = null, query: String? = null) {
        if (_screen.value != Screen.COVERS) coverReturnScreen = _screen.value
        if (system != null) _coversSystem.value = system.coverMenuSystem()
        if (query != null) _coversQuery.value = query
        searchCovers()
        refreshCoverCatalog()
        refreshDownloadedCovers()
        scanSavesForCovers()
        _screen.value = Screen.COVERS
    }

    private var connectionReturnScreen = Screen.LOCAL_TRANSPORT

    fun openConnectionScreen(usb: Boolean) {
        val target = if (usb) Screen.LOCAL_USB else Screen.LOCAL_LAN
        val current = _screen.value
        if (current == target) return
        if (current != Screen.LOCAL_USB && current != Screen.LOCAL_LAN) connectionReturnScreen = current
        if (!usb) prepareLanEntry()
        _screen.value = target
    }

    override fun onCleared() {
        super.onCleared()
        // No detenemos el servidor al cerrar la app: si hay una conexión establecida,
        // el servicio en segundo plano mantiene el motor recibiendo archivos.
    }
}
