package com.cremacloud

import com.cremacloud.core.tr

import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.ExperimentalFoundationApi
import com.cremacloud.ui.WorkspaceNotice
import com.cremacloud.ui.WorkspaceNoticeAction
import com.cremacloud.ui.WorkspaceNoticeActionKind
import com.cremacloud.testtransfer.canOpenSavedFile
import com.cremacloud.testtransfer.openSavedFile
import com.cremacloud.ui.workspaceClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.safeContent
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeContentPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import com.cremacloud.core.isPhysicalUsbSerial
import com.cremacloud.ui.Button
import com.cremacloud.ui.ButtonStyle
import com.cremacloud.ui.FirstRunScreen
import com.cremacloud.ui.WorkspaceSoundPlayer
import com.cremacloud.ui.WorkspaceSectionHeader
import com.cremacloud.ui.CollectionTabs
import com.cremacloud.ui.CollectionLabel
import com.cremacloud.ui.TransferFilter
import com.cremacloud.ui.transferCategory
import com.cremacloud.ui.formatByteSize
import com.cremacloud.ui.workspaceNavPreferences
import com.cremacloud.ui.WorkspaceRouteSound
import com.cremacloud.ui.workspaceGain
import com.cremacloud.ui.workspaceSoundPreferences
import kotlinx.coroutines.flow.first
import com.cremacloud.core.playWorkspaceReadyEffect
import com.cremacloud.ui.resolveFirstRun
import com.cremacloud.core.getConfiguredStorageFolderLabel
import com.cremacloud.ui.persistFirstRun
import com.cremacloud.core.firstRunStoragePath
import com.cremacloud.core.needsLocalFirstRunConfirmation
import com.cremacloud.core.markLocalFirstRunConfirmed
import com.cremacloud.core.prepareFirstRunStorage
import com.cremacloud.ui.LocalButtonStyle
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import com.cremacloud.ui.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.HorizontalDivider
import com.cremacloud.ui.IconButton
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import com.cremacloud.ui.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.PrimaryTabRow
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.hoverable
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.animation.animateColorAsState
import com.cremacloud.ui.DesktopFilesEmpty
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import com.cremacloud.ui.TextButton
import com.cremacloud.ui.GlassSurface
import androidx.compose.runtime.Composable
import com.cremacloud.core.AppLocalization
import com.cremacloud.core.LocalizationStartup
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.keyframes
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.Canvas
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shadow
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.foundation.border
import com.cremacloud.ui.ConfigScreen
import com.cremacloud.ui.DrivePanel
import com.cremacloud.ui.EmulatorScreen
import com.cremacloud.ui.LocalSaveCovers
import androidx.compose.runtime.CompositionLocalProvider
import com.cremacloud.ui.DriveConnection
import com.cremacloud.ui.BackupDetails
import com.cremacloud.ui.ReceivedBackupCard
import com.cremacloud.ui.ReceivedAccountCard
import com.cremacloud.core.ReceivedBackup
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.ui.WiiUVideoConversionDialog
import com.cremacloud.ui.DriveIncidentDetails
import com.cremacloud.ui.rememberDriveConnection
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontFamily
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.cremacloud.ui.NoticeTone
import com.cremacloud.ui.WorkspaceTransitionSound
import com.cremacloud.ui.noticeDepartureCue
import com.cremacloud.core.WorkspaceFileEntry
import com.cremacloud.core.asWorkspaceFile
import com.cremacloud.core.mediaCarousel
import com.cremacloud.ui.WorkspaceFilesDialog
import com.cremacloud.ui.WorkspaceMediaViewer
import com.cremacloud.ui.WorkspaceCueProvider
import com.cremacloud.ui.LocalWorkspaceCue
import com.cremacloud.core.WorkspaceCue
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cremacloud.core.ConnectionNotificationInfo
import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.PlatformBackHandler
import com.cremacloud.core.deleteSavedFile
import com.cremacloud.core.DeviceType
import com.cremacloud.core.GameTitle
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.ui.CoversScreen
import com.cremacloud.core.LocalServerState
import com.cremacloud.core.ReceivedTestPacket
import com.cremacloud.core.SentPacketRecord
import com.cremacloud.core.UsbBridgeState
import com.cremacloud.core.VerifiedPeer
import com.cremacloud.core.setConnectionCloseHandler
import com.cremacloud.core.updateConnectionNotification
import com.cremacloud.core.notifyAndroid
import com.cremacloud.core.showDesktopNotification
import com.cremacloud.testtransfer.OutboxFileSummary
import com.cremacloud.testtransfer.PeerTransport
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.testtransfer.ControlledTransfer
import com.cremacloud.testtransfer.TransferControlAction
import com.cremacloud.ui.ControlledTransferCard
import com.cremacloud.ui.InteriorGlyph
import com.cremacloud.ui.InteriorIcon
import com.cremacloud.ui.LanPage
import com.cremacloud.ui.LanTopology
import com.cremacloud.ui.LanProbeResult
import com.cremacloud.ui.lanBranches
import com.cremacloud.ui.AppNotch
import com.cremacloud.ui.WorkspaceNotchHost
import com.cremacloud.ui.activeLanProbeTarget
import com.cremacloud.ui.NotchPage
import com.cremacloud.ui.NotchConnection
import com.cremacloud.ui.NotchConnectionState
import com.cremacloud.ui.isUsbConnectionTarget
import com.cremacloud.ui.AutoTestUiState
import com.cremacloud.ui.forLan
import com.cremacloud.ui.ClientTestTransferSection
import com.cremacloud.ui.ClientUiState
import com.cremacloud.ui.CremaAppTheme
import com.cremacloud.ui.CREAM_CLOUD_VERSION
import com.cremacloud.ui.SettingsScreen
import com.cremacloud.ui.CremaCloudViewModel
import com.cremacloud.ui.DeviceGlyph
import com.cremacloud.ui.deviceAccent
import com.cremacloud.ui.ReceiveConsentChoice
import com.cremacloud.ui.Screen
import com.cremacloud.ui.ServerTestTransferSection
import com.cremacloud.ui.TransferredFileCard
import com.cremacloud.ui.UiMode
import androidx.compose.ui.text.style.TextAlign
import java.util.Locale
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch




internal enum class ThemeIconKind { HOME, SERVER, CLOUD, DRIVE, LAN, USB, SETTINGS, BACK, PLAY, STOP, CHECK, SEARCH }

@Composable
internal fun ThemeIcon(
    kind: ThemeIconKind,
    modifier: Modifier,
    tint: Color
) {
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val shape = RoundedCornerShape(25)
    val accent = MaterialTheme.colorScheme.primary
    val frame = if (aero) {
        modifier.shadow(5.dp, shape, spotColor = accent)
            .clip(shape)
            .background(
                Brush.verticalGradient(
                    0f to Color.White,
                    0.46f to lerp(Color.White, accent, 0.12f),
                    0.50f to lerp(Color.White, accent, 0.30f),
                    1f to lerp(Color.White, accent, 0.52f)
                )
            )
            .border(1.dp, Color.White, shape)
            .padding(3.dp)
    } else modifier
    val glyph = if (aero) lerp(accent, Color(0xFF102932), 0.58f) else tint
    val asset = when (kind) {
        ThemeIconKind.HOME -> InteriorIcon.INICIO
        ThemeIconKind.SERVER -> InteriorIcon.SERVIDOR
        ThemeIconKind.CLOUD -> InteriorIcon.NUBE
        ThemeIconKind.DRIVE -> InteriorIcon.ARCHIVOS
        ThemeIconKind.LAN -> InteriorIcon.LAN
        ThemeIconKind.USB -> InteriorIcon.USB
        ThemeIconKind.SETTINGS -> InteriorIcon.AJUSTES
        ThemeIconKind.BACK -> InteriorIcon.ATRAS
        ThemeIconKind.PLAY -> InteriorIcon.REPRODUCIR
        ThemeIconKind.STOP -> InteriorIcon.DETENER
        ThemeIconKind.CHECK -> InteriorIcon.CONFIRMAR
        ThemeIconKind.SEARCH -> InteriorIcon.BUSCAR
    }
    InteriorGlyph(asset, frame, glyph)
}


private enum class TransportKind { CABLE, LAN }

@Composable
private fun ConnectionGuideCard(kind: TransportKind) {
    var expanded by remember { mutableStateOf(false) }
    val icon: ThemeIconKind
    val title: String
    val subtitle: String
    val details: List<String>
    when (kind) {
        TransportKind.CABLE -> {
            icon = ThemeIconKind.USB
            title = tr("ui_conexion_por_cable_usb_28c9a0e2")
            subtitle = tr("ui_une_tu_celular_a_e4b0ba49")
            details = listOf(
                tr("ui_conecta_el_celular_por_d7ea961c"),
                tr("ui_en_la_app_de_2d62582c"),
                tr("ui_en_este_dispositivo_define_d7822d95"),
                tr("ui_pulsa_iniciar_prueba_para_31f94502")
            )
        }
        TransportKind.LAN -> {
            icon = ThemeIconKind.LAN
            title = tr("ui_conexion_por_servidor_local_e869471f")
            subtitle = tr("ui_conecta_dispositivos_dentro_de_a7d701d0")
            details = listOf(
                tr("ui_asegurate_de_que_ambos_05832f99"),
                tr("ui_en_uno_de_ellos_54365e08"),
                tr("ui_en_el_otro_escribe_d92bdd68"),
                tr("ui_pulsa_iniciar_prueba_para_31f94502")
            )
        }
    }
    Card(
        colors = CardDefaults.cardColors(
            containerColor = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.45f)
        ),
        modifier = Modifier
            .fillMaxWidth()
            .workspaceClickable { expanded = !expanded }
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                ThemeIcon(
                    kind = icon,
                    modifier = Modifier.size(40.dp),
                    tint = MaterialTheme.colorScheme.onSecondaryContainer
                )
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = title,
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold,
                        color = MaterialTheme.colorScheme.onSecondaryContainer
                    )
                    Text(
                        text = subtitle,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.85f)
                    )
                }
                Text(
                    text = if (expanded) "▲" else "▼",
                    style = MaterialTheme.typography.labelLarge,
                    color = MaterialTheme.colorScheme.onSecondaryContainer
                )
            }
            AnimatedVisibility(
                visible = expanded,
                enter = expandVertically() + fadeIn(),
                exit = shrinkVertically() + fadeOut()
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    HorizontalDivider()
                    details.forEach { line ->
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text("•", color = MaterialTheme.colorScheme.primary, fontWeight = FontWeight.Bold)
                            Text(
                                text = line,
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSecondaryContainer
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
fun App(
    welcomeGeneration: Int = 0,
    onBottomBarSurface: ((Boolean?) -> Unit)? = null,
    launcherIconSettings: (@Composable () -> Unit)? = null,
    onSystemBarAppearance: ((Boolean) -> Unit)? = null
) {
    LaunchedEffect(Unit) { AppLocalization.initialize() }
    when (AppLocalization.startup) {
        LocalizationStartup.LOADING -> return
        LocalizationStartup.FAILED -> {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                Text("CreamCloud no pudo cargar los idiomas. / CreamCloud could not load its languages.")
            }
            return
        }
        LocalizationStartup.READY -> Unit
    }
    val vm: CremaCloudViewModel = viewModel { CremaCloudViewModel() }
    val appearanceReady by vm.appearanceReady.collectAsState()
    var lastWelcome by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(-1) }
    var ready by remember { mutableStateOf(false) }
    val showingWelcome = lastWelcome != welcomeGeneration
    LaunchedEffect(welcomeGeneration, ready) {
        if (showingWelcome && ready) {
            delay(740)
            lastWelcome = welcomeGeneration
        }
    }
    androidx.compose.runtime.CompositionLocalProvider(
        com.cremacloud.ui.LocalSystemBarAppearance provides onSystemBarAppearance
    ) {
    Box(Modifier.fillMaxSize()) {
        WorkspaceCueProvider {
            com.cremacloud.ui.UpdateSessionProvider(vm.platformInfo.deviceType.isAndroid) {
                CreamCloudWorkspace(vm, launcherIconSettings, onBottomBarSurface, onReady = { ready = true })
            }
        }
        AnimatedVisibility(showingWelcome && appearanceReady, enter = fadeIn(tween(90)), exit = fadeOut(tween(170))) {
            val theme by vm.currentTheme.collectAsState()
            val style by vm.buttonStyle.collectAsState()
            com.cremacloud.ui.CoffeeWelcome(replay = welcomeGeneration, theme = theme, buttonStyle = style, appearanceMode = vm.appearanceMode.collectAsState().value)
        }
    }
    }
}

@Composable
@OptIn(ExperimentalLayoutApi::class, ExperimentalFoundationApi::class)
private fun CreamCloudWorkspace(
    vm: CremaCloudViewModel, launcherIconSettings: (@Composable () -> Unit)?,
    onBottomBarSurface: ((Boolean?) -> Unit)?, onReady: () -> Unit
) {
    val appearanceReady by vm.appearanceReady.collectAsState()
    if (!appearanceReady) return
    val updateSession = com.cremacloud.ui.LocalUpdateSession.current
    var setupComplete by remember { mutableStateOf<Boolean?>(null) }
    LaunchedEffect(Unit) {
        setupComplete = resolveFirstRun(getConfiguredStorageFolderLabel() != null, needsLocalFirstRunConfirmation())
    }
    val theme by vm.currentTheme.collectAsState()
    val style by vm.buttonStyle.collectAsState()
    val appearanceMode by vm.appearanceMode.collectAsState()
    if (setupComplete == null) return
    LaunchedEffect(Unit) { onReady() }
    var replaySetup by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(false) }
    if (replaySetup) {
        val prefs by androidx.compose.runtime.produceState<
            Pair<com.cremacloud.ui.WorkspaceSoundPrefs, com.cremacloud.ui.NotchPreferences>?
        >(null) {
            value = workspaceSoundPreferences.first() to com.cremacloud.ui.notchPreferences.first()
        }
        val saved = prefs
        if (saved != null) {
            FirstRunScreen(
                android = vm.platformInfo.deviceType.isAndroid, initialTheme = theme, initialStyle = style,
                initialFolder = remember { firstRunStoragePath() },
                initialSound = saved.first, initialNotch = saved.second, initialAppearanceMode = appearanceMode,
                onExitPreview = { replaySetup = false }
            ) { choices ->
                persistFirstRun(choices, updateSession.automaticPreferenceKey)
                AppLocalization.applyPersistedPreference(choices.language)
                vm.applyCompletedSetup(choices)
                replaySetup = false
            }
        }
        return
    }
    if (setupComplete == false) {
        val initialFolder = remember { firstRunStoragePath() }
        FirstRunScreen(
            android = vm.platformInfo.deviceType.isAndroid,
            initialTheme = theme,
            initialStyle = style,
            initialAppearanceMode = appearanceMode,
            initialFolder = initialFolder
        ) { choices ->
            prepareFirstRunStorage()
            persistFirstRun(choices, updateSession.automaticPreferenceKey)
            AppLocalization.applyPersistedPreference(choices.language)
            markLocalFirstRunConfirmed()
            vm.applyCompletedSetup(choices)
            if (choices.effects) playWorkspaceReadyEffect(workspaceGain(workspaceSoundPreferences.first().masterVolume, choices.effectsVolume))
            kotlinx.coroutines.delay(520)
            setupComplete = true
        }
        return
    }
    WorkspaceSoundPlayer()
    val driveConnection = rememberDriveConnection()
    val decoration by com.cremacloud.ui.decorationPreferences.collectAsState(com.cremacloud.ui.DecorationPrefs())
    val reducedMotion by com.cremacloud.ui.reducedMotionPreference.collectAsState(false)
    CremaAppTheme(
        theme = theme,
        buttonStyle = style,
        appearanceMode = appearanceMode, decoration=decoration, reducedMotion=reducedMotion
    ) {
        val serverState by vm.serverState.collectAsState()
        val receivedPackets by vm.receivedPackets.collectAsState()
        val verifiedPeers by vm.verifiedPeers.collectAsState()
        val usbState by vm.usbState.collectAsState()
        val clientState by vm.clientState.collectAsState()
        val videoConversion by vm.videoConversionPrompt.collectAsState()
        videoConversion?.let { WiiUVideoConversionDialog(it, vm::resolveVideoConversion) }
        val connectionRecovery by vm.connectionRecovery.collectAsState()
        val deviceName by vm.deviceNameInput.collectAsState()
        val portInput by vm.portInput.collectAsState()
        val serverReceivedFiles by vm.serverReceivedFiles.collectAsState()
        val transferHistory by vm.transferHistory.collectAsState()
        val hiddenHistory by vm.hiddenHistoryIds.collectAsState()
        LaunchedEffect(driveConnection) { driveConnection.loadReceived() }
        LaunchedEffect(serverReceivedFiles, clientState.clientTransferredFiles) {
            driveConnection.ingestTransfers(serverReceivedFiles + clientState.clientTransferredFiles.filter {
                it.direction == com.cremacloud.testtransfer.TransferDirection.DOWNLOADED_FROM_SERVER
            })
        }
        val screen by vm.screen.collectAsState()
        WorkspaceRouteSound(screen, returning = screen == Screen.MODE_SELECT)
        var openReceivedAccounts by remember { mutableStateOf(false) }
        var openEmulatorSettings by remember { mutableStateOf(false) }
        LaunchedEffect(screen) {
            if (screen != Screen.EMULATOR && screen != Screen.CONFIG) openEmulatorSettings = false
            if (screen != Screen.EMULATOR && screen != Screen.TRANSFER) openReceivedAccounts = false
        }
        val autoTest by vm.autoTest.collectAsState()
        val mobileWorkspace = vm.platformInfo.deviceType.isAndroid
        val navPrefs by remember(mobileWorkspace) { workspaceNavPreferences(mobileWorkspace) }
            .collectAsState(WorkspaceNavigationPrefs(true, workspaceNavigation(mobileWorkspace)))
        val displayedNav = navPrefs.displayed
        val needsHome = WorkspaceDestination.HOME !in displayedNav && screen != Screen.MODE_SELECT
        val needsSettings = WorkspaceDestination.SETTINGS !in displayedNav && screen != Screen.CONFIG
        val notchSettings by com.cremacloud.ui.notchPreferences.collectAsState(com.cremacloud.ui.NotchPreferences())
        var showIncidents by remember { mutableStateOf(false) }
        var showLocalFiles by remember{mutableStateOf(false)}
        if(showLocalFiles) WorkspaceFilesDialog{showLocalFiles=false}
        val currentIssues = listOfNotNull(
            serverState.lastError,
            autoTest.error,
            clientState.statusBanner.takeIf { clientState.isErrorBanner },
            driveConnection.lanIssue
        ).distinct()
        val noticeScope = rememberCoroutineScope()
        val noticeHistory by com.cremacloud.ui.workspaceNotices.collectAsState(emptyList())
        val disconnected by vm.lastDisconnected.collectAsState()
        var activeDisconnect by remember { mutableStateOf<com.cremacloud.ui.DisconnectedDevice?>(null) }
        LaunchedEffect(disconnected?.id) {
            val event = disconnected
            activeDisconnect = event
            if (event != null) {
                delay(4500)
                activeDisconnect = null
            }
        }
        val errorNotices = listOfNotNull(
            driveConnection.incident?.reason, driveConnection.lanIssue,
            autoTest.error?.takeIf { autoTest.noticeEligible }?.let { tr("ui_conexion_con_equipo_detectado_7f5cd624", it) },
            clientState.statusBanner.takeIf { clientState.isErrorBanner && clientState.remoteDeviceType != null }
                ?.takeUnless { it == autoTest.error }
        ).distinct()
        var activeNotice by remember { mutableStateOf<String?>(null) }
        LaunchedEffect(errorNotices) {
            val recent = com.cremacloud.ui.recordWorkspaceNotices(errorNotices)
            activeNotice = recent
            if (recent != null) {
                delay(4500)
                activeNotice = null
            }
        }
        val connectionIssues = currentIssues
        val driveUpload by driveConnection.upload.collectAsState()
        val driveDownloadSample by driveConnection.downloadingSample.collectAsState()
        val lanDownloadSample by vm.lanDownloadSample.collectAsState()
        val lanUploadActivity by vm.lanUploadActivity.collectAsState()
        val controlledTransfers by vm.controlledTransfers.collectAsState()
        val activeDriveUpload = driveUpload?.takeIf { it.status == com.cremacloud.ui.DriveUploadStatus.UPLOADING }
        com.cremacloud.ui.StartupUpdateHost(home = screen == Screen.MODE_SELECT,
            idle = !showIncidents && videoConversion == null && connectionRecovery == null &&
            !clientState.isTransferringFile && controlledTransfers.isEmpty() &&
            activeDriveUpload == null && driveDownloadSample == null && lanDownloadSample == null &&
            lanUploadActivity == null && !driveConnection.busy)
        val incidentCount = noticeHistory.count { !it.read }
        val showNoticeAddresses by com.cremacloud.ui.showLanAddressesPreference.collectAsState(initial = false)
        fun noticeText(message: String) = if (showNoticeAddresses) message else com.cremacloud.ui.hideLanAddresses(message)
        var activeTransferNotice by remember { mutableStateOf<FloatingWorkspaceNotice?>(null) }
        LaunchedEffect(activeTransferNotice) {
            if (activeTransferNotice != null) {
                delay(4500)
                activeTransferNotice = null
            }
        }
        suspend fun showTransferNotice(message: String, tone: NoticeTone, action: WorkspaceNoticeAction? = null) {
            val saved = com.cremacloud.ui.recordWorkspaceNotices(listOf(message), tone, action = action)
            if (saved != null) activeTransferNotice = FloatingWorkspaceNotice(saved, null, tone,
                WorkspaceNotice(saved, false, tone = tone, action = action).key)
        }
        val playCue = LocalWorkspaceCue.current
        fun dismissNoticeBubble(message: String? = null) {
            if (message == null || activeNotice == message) activeNotice = null
            if (message == null || activeTransferNotice?.message == message) activeTransferNotice = null
            if (message == null || activeDisconnect?.message == message) activeDisconnect = null
        }
        var selectedNotice by remember { mutableStateOf<String?>(null) }
        var confirmClearNotices by remember { mutableStateOf(false) }
        if (showIncidents) {
            Dialog(onDismissRequest = { showIncidents = false },
                properties = DialogProperties(usePlatformDefaultWidth = false)) {
                BoxWithConstraints(Modifier.fillMaxSize().safeContentPadding().padding(horizontal = 12.dp, vertical = 14.dp),
                    contentAlignment = Alignment.Center) {
                    val panelHeight = minOf(maxHeight * .92f, 740.dp)
                    Surface(Modifier.widthIn(max = 680.dp).fillMaxWidth().height(panelHeight),
                        shape = RoundedCornerShape(24.dp), color = MaterialTheme.colorScheme.surface,
                        tonalElevation = 5.dp) {
                    Column(Modifier.fillMaxSize().padding(horizontal = 14.dp, vertical = 10.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        val colors = MaterialTheme.colorScheme
                        Box(Modifier.size(38.dp).background(colors.secondaryContainer, CircleShape), contentAlignment = Alignment.Center) {
                            InteriorGlyph(InteriorIcon.AVISOS, Modifier.size(20.dp), colors.onSecondaryContainer)
                        }
                        Column(Modifier.weight(1f)) {
                            Text(tr("ui_avisos_1af940fa"), style = MaterialTheme.typography.titleLarge)
                            if (incidentCount > 0) Text(tr("ui_sin_leer_a90a8d4f", incidentCount), style = MaterialTheme.typography.bodySmall)
                        }
                        IconButton(onClick = { showIncidents = false }, modifier = Modifier.size(42.dp).semantics {
                            contentDescription = tr("ui_cerrar_avisos_14e5494a")
                        }) { Text("×", style = MaterialTheme.typography.titleLarge) }
                    }
                    AnimatedVisibility(
                        visible = selectedNotice == null && noticeHistory.isNotEmpty(),
                        enter = fadeIn(tween(150)) + expandVertically(tween(190)),
                        exit = fadeOut(tween(160)) + shrinkVertically(tween(210))
                    ) {
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
                            TextButton(onClick = { confirmClearNotices = true }) {
                                Text(tr("ui_eliminar_todas_las_notificaciones_55137f15"), color = MaterialTheme.colorScheme.error)
                            }
                        }
                    }
                    HorizontalDivider()
                    val listState = rememberLazyListState()
                    val detailState = rememberLazyListState()
                    LazyColumn(Modifier.fillMaxWidth().weight(1f), state = if (selectedNotice == null) listState else detailState,
                        contentPadding = PaddingValues(bottom = 6.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        if (noticeHistory.isEmpty()) item(key = "workspace-notice-empty") {
                            Box(Modifier.animateItem(fadeInSpec = tween(220, delayMillis = 110))) {
                                com.cremacloud.ui.WorkspaceEmptyState(
                                    tr("ui_sin_avisos_por_ahora_e33df159"), tr("ui_aqui_apareceran_las_novedades_f4c28615"), InteriorIcon.AVISOS
                                )
                            }
                        }
                        items(noticeHistory.filter { selectedNotice == null || it.key == selectedNotice }, key = { it.key }) { notice ->
                            val colors = MaterialTheme.colorScheme
                            Surface(
                                Modifier.fillMaxWidth().animateItem(
                                    fadeInSpec = tween(150), fadeOutSpec = tween(210)
                                ).combinedClickable(
                                    onClick = { selectedNotice = notice.key },
                                    onLongClick = { playCue(WorkspaceCue.KEY); selectedNotice = notice.key }
                                ), shape = RoundedCornerShape(14.dp),
                                color = if (notice.read) colors.surfaceContainerLow else colors.secondaryContainer,
                                contentColor = if (notice.read) colors.onSurface else colors.onSecondaryContainer,
                                border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant)
                            ) {
                                Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                                    Row(horizontalArrangement = Arrangement.spacedBy(9.dp), verticalAlignment = Alignment.CenterVertically) {
                                        val (accentBg, accentInk) = noticeColors(notice.tone, colors)
                                        Box(Modifier.size(36.dp).background(accentBg, RoundedCornerShape(10.dp)),
                                            contentAlignment = Alignment.Center) {
                                            val device = notice.deviceType
                                            if (device != null) DeviceGlyph(device, Modifier.size(23.dp), accentInk)
                                            else InteriorGlyph(noticeIcon(notice.tone), Modifier.size(19.dp), accentInk)
                                        }
                                        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                                            val category = if (notice.deviceType == null) notice.tone.label else tr("ui_desconexion_23c4a447")
                                            Text(category + if (notice.read) tr("ui_leido_cfb4db5e") else tr("ui_sin_leer_dda0da55"), style = MaterialTheme.typography.labelSmall)
                                            Text(noticeText(notice.message), style = MaterialTheme.typography.bodyMedium)
                                        }
                                        IconButton(cue = null, onClick = {
                                            noticeScope.launch {
                                                if (com.cremacloud.ui.deleteWorkspaceNoticeByKey(notice.key)) {
                                                    dismissNoticeBubble(notice.message)
                                                    playCue(WorkspaceCue.NOTICE_DELETE)
                                                    if (selectedNotice == notice.key) {
                                                        delay(220)
                                                        if (selectedNotice == notice.key) selectedNotice = null
                                                    }
                                                }
                                            }
                                        }, modifier = Modifier.semantics { contentDescription = tr("ui_eliminar_aviso_6d19cd49") }) {
                                            InteriorGlyph(InteriorIcon.PAPELERA, Modifier.size(19.dp), colors.error)
                                        }
                                    }
                                    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                        if (selectedNotice == null) OutlinedButton(onClick = { selectedNotice = notice.key }) {
                                            Text(tr("ui_ver_detalles_3eb6d473"))
                                        }
                                        if (!notice.read) TextButton(cue = WorkspaceCue.MARK, onClick = {
                                            noticeScope.launch { com.cremacloud.ui.markWorkspaceNoticeReadByKey(notice.key) }
                                        }) { Text(tr("ui_marcar_leido_02e1d92e")) }
                                    }
                                    val action = notice.action
                                    if (selectedNotice == notice.key && action != null) {
                                        when (action.kind) {
                                            WorkspaceNoticeActionKind.RECEIVED -> {
                                                val record = (serverReceivedFiles + clientState.clientTransferredFiles + transferHistory)
                                                    .firstOrNull { it.id == action.id && it.id !in hiddenHistory &&
                                                        it.sha256Valid && (it.direction == TransferDirection.DOWNLOADED_FROM_SERVER ||
                                                        it.direction == TransferDirection.RECEIVED_FROM_CLIENT) }
                                                if (record != null) {
                                                    Text(tr("ui_origen_90ae39c7", noticeText(record.peerDeviceName ?: record.peerName)),
                                                        style = MaterialTheme.typography.bodySmall)
                                                    val safeMedia = record.filename.substringAfterLast('.', "").lowercase() in
                                                        setOf("png","jpg","jpeg","webp","gif","bmp","mp4","mkv","mov","avi","webm",
                                                            "mp3","wav","aac","m4a","flac","ogg","opus")
                                                    val path = record.savedPath
                                                    if (safeMedia && path != null && canOpenSavedFile()) {
                                                        OutlinedButton(onClick = {
                                                            if (!openSavedFile(path)) {
                                                                val message = tr("ui_no_hay_una_aplicacion_4b0095a7", record.filename, record.mimeType)
                                                                notifyAndroid(tr("ui_no_se_pudo_abrir_03ce783e"), message)
                                                                showDesktopNotification(tr("ui_no_se_pudo_abrir_03ce783e"), message, null)
                                                            }
                                                        }) { Text(tr("ui_abrir_archivo_45c91715")) }
                                                    }
                                                    // Non-media (including saves/accounts) stays in the
                                                    // existing reviewed transfer/restore route, never executed.
                                                    OutlinedButton(onClick = { showIncidents = false; vm.openTransfer() }) {
                                                        Text(tr("ui_ver_archivos_c93776d9"))
                                                    }
                                                }
                                            }
                                            WorkspaceNoticeActionKind.OUTBOUND -> Unit // evidence only; never replay an old upload
                                            WorkspaceNoticeActionKind.INCOMING -> {
                                                val item = clientState.serverOutbox.firstOrNull {
                                                    it.id == action.id && action.peer == clientState.targetAddress &&
                                                        clientState.canTransferFiles
                                                }
                                                if (item != null) OutlinedButton(onClick = {
                                                    val live = vm.clientState.value
                                                    val exact = live.serverOutbox.firstOrNull {
                                                        it.id == action.id && action.peer == live.targetAddress && live.canTransferFiles
                                                    }
                                                    if (exact != null) {
                                                        showIncidents = false
                                                        vm.requestDownload(exact)
                                                    }
                                                }) { Text(tr("ui_ver_detalles_3eb6d473") + " · " + tr("ui_descargar_8b98cb1d")) }
                                            }
                                        }
                                    }
                                    if (driveConnection.incident?.reason == notice.message) DriveIncidentDetails(driveConnection)
                                }
                            }
                        }
                    }
                    if (selectedNotice != null) TextButton(onClick = { selectedNotice = null }) { Text(tr("ui_volver_al_historial_41a7967f")) }
                    }
                    }
                }
            }
        }
        if (confirmClearNotices) AlertDialog(
            onDismissRequest = { confirmClearNotices = false },
            title = { Text(tr("ui_eliminar_todas_las_notificaciones_d1c323c8")) },
            text = { Text(tr("ui_solo_se_borraran_los_f55db97b")) },
            dismissButton = { TextButton(onClick = { confirmClearNotices = false }) { Text(tr("ui_cancelar_c111e0ab")) } },
            confirmButton = { Button(cue = null, onClick = {
                confirmClearNotices = false
                noticeScope.launch {
                    if (com.cremacloud.ui.clearWorkspaceNotices()) {
                        selectedNotice = null
                        dismissNoticeBubble()
                        playCue(WorkspaceCue.NOTICE_CLEAR)
                    }
                }
            }) { Text(tr("ui_eliminar_todas_e60e19db")) } }
        )
        val uiMode by vm.uiMode.collectAsState()
        val pendingReceive by vm.pendingReceive.collectAsState()
        val receivePolicy by vm.receivePolicy.collectAsState()
        val storageFolderLabel by vm.storageFolderLabel.collectAsState()
        val coverStatus by vm.coverStatus.collectAsState()
        val coversSystem by vm.coversSystem.collectAsState()
        val coversQuery by vm.coversQuery.collectAsState()
        val coversResults by vm.coversResults.collectAsState()
        val downloadedCovers by vm.downloadedCovers.collectAsState()
        val smartCoverDownload by vm.smartCoverDownload.collectAsState()
        LaunchedEffect(driveConnection.received, driveConnection.files, smartCoverDownload) {
            val localTitles = driveConnection.received.flatMap { backup ->
                backup.games.map { "${it.name}.zip" }
            }
            val remoteTitle = driveConnection.currentDriveGameName?.takeIf { driveConnection.files.orEmpty().any { it.isSaveFolder } }
            vm.downloadCoversForSaves((localTitles + listOfNotNull(remoteTitle?.let { "$it.zip" })).distinct())
        }
        val coverDownloads by vm.coverDownloads.collectAsState()
        val coverAlternatives by vm.coverAlternatives.collectAsState()
        val catalogLoading by vm.catalogLoading.collectAsState()
        val catalogUnavailable by vm.catalogUnavailable.collectAsState()
        var coverActivityRequest by remember { mutableIntStateOf(0) }
        var coverSelectionActive by remember { mutableStateOf(false) }
        var requestedCover by remember { mutableStateOf<GameTitle?>(null) }
        val pendingCovers = remember(coverDownloads) { coverDownloads.values.filter { it.isPending } }
        val activeCoverTitles = remember(pendingCovers, coverAlternatives) {
            (coverAlternatives.values + pendingCovers.sortedBy { it.phase.ordinal }.asReversed().map { it.title }).distinct()
        }
        val snackbarHostState = remember { SnackbarHostState() }
        val coroutineScope = rememberCoroutineScope()
        var wasVerified by remember { mutableStateOf(false) }
        val incomingQueue by vm.incomingFiles.collectAsState()
        LaunchedEffect(clientState.isConnectionVerified) {
            if (clientState.isConnectionVerified && !wasVerified) {
                snackbarHostState.showSnackbar(tr("ui_conexion_exitosa_listo_para_4233e08d"))
            }
            wasVerified = clientState.isConnectionVerified
        }

        val lan by vm.lanConnections.collectAsState()
        val lanActions = vm.lanActions
        val workspaceDevices = com.cremacloud.ui.workspaceDockDevices(
            vm.platformInfo.deviceType, setOf(deviceName, vm.platformInfo.defaultDeviceName, serverState.deviceName),
            clientState, verifiedPeers,
            usbAvailable = !usbState.isSupported || !usbState.adbAvailable ||
                usbState.devices.any { it.state == "device" && isPhysicalUsbSerial(it.serial) },
            lastUsbTest = autoTest.measurement.takeIf { autoTest.target == clientState.targetAddress.trim() }
        ).filter { it.usb } + lan.dockDevices
        val hasClientLink = clientState.canTransferFiles || clientState.isConnectionVerified
        val activePeer = verifiedPeers.firstOrNull { it.isReady }
        val hasActiveConnection = hasClientLink || activePeer != null
        val usbLink = isUsbConnectionTarget(if (hasClientLink) clientState.targetAddress else activePeer?.peerIp.orEmpty())
        val notification = if (hasActiveConnection) {
            ConnectionNotificationInfo(
                visible = true,
                transportLabel = if (usbLink) tr("ui_usb_adb_862833d2") else "LAN",
                targetAddress = if (hasClientLink) clientState.targetAddress else activePeer?.peerIp.orEmpty(),
                verified = true,
                serverLabel = if (hasClientLink) clientState.verifiedServerLabel else activePeer?.peerName,
                deviceModelLabel = vm.platformInfo.defaultDeviceName
            )
        } else null
        LaunchedEffect(notification) {
            updateConnectionNotification(notification)
        }
        LaunchedEffect(Unit) {
            setConnectionCloseHandler { vm.finalizeConnection() }
        }
        DisposableEffect(Unit) {
            onDispose { setConnectionCloseHandler(null) }
        }

        // Verificación mutua reactiva: si el otro lado ya superó su prueba y reportó el
        // resultado positivo, este lado se marca como listo automáticamente sin repetirla.
        LaunchedEffect(vm) {
            while (true) {
                delay(if (vm.clientState.value.canTransferFiles) 550 else 2_000)
                vm.refreshWorkspaceUsb()
                vm.refreshMutualVerification()
                vm.autoRecoverConnection()
            }
        }

        // Notificación Android al recibir un archivo descargado del servidor.
        var lastDownloadedFileId by remember { mutableStateOf<String?>(null) }
        LaunchedEffect(clientState.clientTransferredFiles) {
            val newest = clientState.clientTransferredFiles.firstOrNull()
            if (newest != null && newest.id != lastDownloadedFileId && newest.direction == TransferDirection.DOWNLOADED_FROM_SERVER) {
                lastDownloadedFileId = newest.id
                showTransferNotice(tr("ui_archivo_recibido_2f594bf7", newest.filename), NoticeTone.SUCCESS,
                    WorkspaceNoticeAction(WorkspaceNoticeActionKind.RECEIVED, newest.id))
                notifyAndroid(
                    title = tr("ui_archivo_recibido_a78ce29f"),
                    message = tr("ui_descargado_desde_c7bca352", newest.filename, newest.peerDeviceName ?: tr("ui_el_servidor_8b26d439"), newest.transport?.labelEs ?: "local")
                )
            }
        }

        // Mantiene el outbox actualizado fuera de la pantalla Enviar/Recibir para
        // poder avisar de archivos pendientes aunque no estés ahí.
        LaunchedEffect(clientState.canTransferFiles, clientState.targetAddress, screen) {
            while (clientState.canTransferFiles) {
                vm.refreshServerOutbox()
                delay(if (screen == Screen.TRANSFER) 2000 else 5000)
            }
        }
        val seenPendingIds = remember(clientState.targetAddress) { mutableStateListOf<String>() }
        LaunchedEffect(clientState.serverOutbox, screen, clientState.targetAddress, clientState.canTransferFiles) {
            if (screen == Screen.TRANSFER || !clientState.canTransferFiles) return@LaunchedEffect
            clientState.serverOutbox.forEach { item ->
                if (item.id !in seenPendingIds) {
                    seenPendingIds.add(item.id)
                    showTransferNotice(tr("ui_archivo_pendiente_b0cc0486", item.filename), NoticeTone.INFO,
                        WorkspaceNoticeAction(WorkspaceNoticeActionKind.INCOMING, item.id, peer = clientState.targetAddress))
                    notifyAndroid(
                        title = tr("ui_archivo_pendiente_b8a3a6fa"),
                        message = tr("ui_pendiente_por_aceptar_toca_811bb46b", item.filename, formatSizeForDialog(item.sizeBytes))
                    )
                }
            }
        }

        val lanScreen = screen == Screen.LOCAL_LAN
        val visibleClient = if (lanScreen) clientState.forLan() else clientState
        val visiblePeer = if (lanScreen) verifiedPeers.firstOrNull { it.isReady && !isUsbConnectionTarget(it.peerIp) } else activePeer
        val visibleClientLink = visibleClient.canTransferFiles || visibleClient.isConnectionVerified
        val visibleLink = visibleClientLink || visiblePeer != null
        val recovery = connectionRecovery?.takeUnless { visibleLink || (lanScreen && isUsbConnectionTarget(it.target)) }
        val driveAccount = driveConnection.account
        val usbRoute = when {
            lanScreen -> false
            visibleLink -> usbLink
            recovery != null -> isUsbConnectionTarget(recovery.target)
            screen == Screen.LOCAL_USB -> true
            else -> false
        }
        val connection = when {
            visibleLink -> {
                val transport = if (usbRoute) "USB" else "LAN"
                val target = if (visibleClientLink) visibleClient.targetAddress else visiblePeer?.peerIp.orEmpty()
                val name = if (visibleClientLink) visibleClient.verifiedServerLabel
                    else visiblePeer?.let { it.peerDeviceType.displayName(it.peerName) }
                NotchConnection(
                    title = name?.takeIf { it.isNotBlank() } ?: tr("ui_dispositivo_conectado_870755af"),
                    detail = if (usbRoute) tr("ui_usb_a586506a", target) else lan.linked.firstOrNull { (it.probeTarget==target || it.displayAddress==target) }?.let { branch -> "LAN · ${lan.checks[branch.key]?.quality?.label ?: tr("ui_sin_medir_4c58d8f9")}" } ?: tr("ui_lan_ip_oculta_calidad_fe3a0c00"),
                    state = NotchConnectionState.CONNECTED
                )
            }
            recovery != null -> NotchConnection(
                title = if (recovery.retrying) tr("ui_reconectando_540671d0") else tr("ui_conexion_interrumpida_38c65dea"),
                detail = listOfNotNull(if (usbRoute) "USB" else "LAN", recovery.peerName, if (usbRoute) recovery.target else tr("ui_ip_oculta_c476b4d2"))
                    .distinct().joinToString(" · "),
                state = NotchConnectionState.LOST
            )
            serverState.isRunning -> NotchConnection(
                tr("ui_servidor_local_disponible_0d400275"),
                tr("ui_puerto_0bf84c21", if (usbRoute) "USB" else "LAN", serverState.port),
                NotchConnectionState.WAITING
            )
            driveAccount != null && screen in setOf(Screen.CLOUD, Screen.GOOGLE_DRIVE) -> NotchConnection(
                tr("ui_google_drive_07c2964c"),
                driveAccount.email,
                NotchConnectionState.CLOUD
            )
            screen == Screen.LOCAL_USB || screen == Screen.LOCAL_LAN -> NotchConnection(
                tr("ui_sin_conexion_f144d6e6", if (usbRoute) "USB" else "LAN"),
                if (usbRoute) visibleClient.targetAddress else tr("ui_ip_oculta_c476b4d2"),
                NotchConnectionState.WAITING
            )
            else -> NotchConnection(tr("ui_sin_conexion_local_32d5ba2d"), tr("ui_usb_o_lan_7c41cd40"), NotchConnectionState.IDLE)
        }

        val canCloseAllLan = workspaceDevices.any { !it.usb }
        val canCloseAllUsb = workspaceDevices.any { it.usb } ||
            usbState.activeForwardSerial != null || usbState.activeReverseSerial != null
        var closeAllUsb by remember { mutableStateOf<Boolean?>(null) }
        var closeDevice by remember { mutableStateOf<com.cremacloud.ui.DockDevice?>(null) }
        val recentClosed = disconnected?.takeUnless { event ->
            workspaceDevices.any { it.name == event.name && it.usb == event.usb }
        }?.let { com.cremacloud.ui.DockDevice("closed:" + it.id, it.name, it.usb, false, type = it.type, disconnected = true) }
        var showEndConnectionDialog by remember { mutableStateOf(false) }
        val stillClosable = when (closeAllUsb) {
            true -> canCloseAllUsb
            false -> canCloseAllLan
            null -> closeDevice?.let { selected -> workspaceDevices.any { it.address == selected.address } } == true
        }
        LaunchedEffect(stillClosable) {
            if (!stillClosable) {
                showEndConnectionDialog = false
                closeAllUsb = null
                closeDevice = null
            }
        }

        Box(modifier = Modifier.fillMaxSize()) {
            PlatformBackHandler(
                enabled = screen != Screen.MODE_SELECT || pendingReceive != null || incomingQueue.isNotEmpty(),
                onBack = {
                    if (pendingReceive != null) {
                        vm.resolveReceive(ReceiveConsentChoice.DENY)
                    } else {
                        vm.dismissAllIncoming()
                        vm.goBack()
                    }
                }
            )
            val palette = MaterialTheme.colorScheme
            val wallpaper = Modifier.workspaceWallpaper(palette.background, palette.primary,
                aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER, artwork=com.cremacloud.ui.LocalDecoration.current.wallpaper)
            Surface(
                modifier = Modifier.fillMaxSize(),
                color = palette.background
            ) {
                WorkspaceLayout(
                    screen = screen,
                    wallpaper = wallpaper,
                    compactNavigation = mobileWorkspace,
                    destinations = displayedNav,
                    onBottomBarSurface = onBottomBarSurface,
                    activity = { onHeaderHeight ->
                        AppNotch(
                        preferences = notchSettings,
                        dockTabs = true,
                        onDesktopHeaderHeight = onHeaderHeight,
                        driveUpload = activeDriveUpload,
                        notice = driveConnection.incident?.reason ?: connectionIssues.firstOrNull(),
                        backButton = if (needsHome || needsSettings) {
                            {
                                WorkspaceRecoveryControls(needsHome, needsSettings,
                                    onHome = { vm.dismissAllIncoming(); vm.openHome() },
                                    onSettings = { vm.dismissAllIncoming(); vm.openConfig() })
                            }
                        } else null,
                        connection = connection,
                        devices = workspaceDevices + listOfNotNull(recentClosed),
                        onCloseDevice = { device ->
                            closeDevice = device
                            showEndConnectionDialog = true
                        },
                        localDeviceType = vm.platformInfo.deviceType,
                        onTestDevice = vm::testDockDevice,
                        onCancelLanProbe = lanActions.cancelProbes,
                        localDownload = clientState.downloadingFilename,
                        driveDownload = driveConnection.downloadingFilename,
                        localUploadActivity = lanUploadActivity,
                        controlledTransfers = controlledTransfers,
                        onTransferControl = vm::controlTransfer,
                        localDownloadActivity = clientState.downloadingFilename?.let { filename ->
                            com.cremacloud.ui.DockTransferActivity(
                                filename,
                                com.cremacloud.ui.hideLanAddresses(clientState.verifiedServerLabel ?: clientState.remoteDeviceName ?: tr("ui_equipo_conectado_bdff3d44")),
                                tr("ui_este_dispositivo_2ec91ac1"),
                                if (usbRoute) "USB" else "LAN",
                                when {
                                    !clientState.canTransferFiles -> tr("ui_conexion_no_verificada_6e2367fa")
                                    lanDownloadSample?.fraction == 1f -> tr("ui_verificando_y_guardando_9a2b6b86")
                                    else -> tr("ui_recibiendo_9323a495")
                                },
                                lanDownloadSample
                            )
                        },
                        driveDownloadSample = driveDownloadSample,
                        coverDownloadCount = pendingCovers.size + coverAlternatives.size,
                        activeCoverTitles = activeCoverTitles,
                        mobileCoverActivity = if (vm.platformInfo.deviceType.isAndroid) {
                            val downloads = pendingCovers.filter { it.phase == com.cremacloud.ui.CoverDownloadPhase.DOWNLOADING }
                            downloads.map { download ->
                                val progress = download.progress?.takeIf { it.total > 0 }
                                    ?.let { (it.checked.toFloat() / it.total).coerceIn(0f, 1f) }
                                com.cremacloud.ui.DockCoverActivity(download.title, progress)
                            } + coverAlternatives.values.filterNot { title -> downloads.any { it.title == title } }
                                .distinct().map { com.cremacloud.ui.DockCoverActivity(it, null) }
                        } else null,
                        pendingLocalFiles = clientState.serverOutbox.size,
                        retrying = recovery?.retrying == true,
                        onOpenConnection = {
                            when (connection.state) {
                                NotchConnectionState.IDLE -> vm.selectLocal()
                                NotchConnectionState.CLOUD -> vm.selectGoogleDrive()
                                else -> vm.openConnectionScreen(usbRoute)
                            }
                        },
                        onResumeConnection = if (recovery == null) null else vm::resumeConnection,
                        closeLan = if (canCloseAllLan) ({
                            closeDevice = null
                            closeAllUsb = false
                            showEndConnectionDialog = true
                        }) else null,
                        closeUsb = if (canCloseAllUsb) ({
                            closeDevice = null
                            closeAllUsb = true
                            showEndConnectionDialog = true
                        }) else null,
                        incidentCount = incidentCount,
                        driveLinked = driveAccount != null,
                        onOpenIncidents = { selectedNotice = null; showIncidents = true },
                        onOpenFiles = vm::openTransfer,
                        onOpenDrive = vm::selectGoogleDrive,
                        onOpenCovers = {
                            requestedCover = null
                            coverActivityRequest++
                            vm.openCovers(query = "")
                        },
                        onOpenEmulator = vm::openEmulator,
                        onOpenCover = { title ->
                            requestedCover = title
                            coverActivityRequest++
                            vm.openCovers(system = title.system, query = title.titleId)
                        }
                    )
                    },
                    onNavigate = { destination ->
                        vm.dismissAllIncoming()
                        when (destination) {
                            WorkspaceDestination.HOME -> vm.openHome()
                            WorkspaceDestination.LIBRARY -> { openEmulatorSettings = false; vm.openEmulator() }
                            WorkspaceDestination.CONNECTIONS -> vm.selectLocal()
                            WorkspaceDestination.CLOUD -> vm.selectGoogleDrive()
                            WorkspaceDestination.COVERS -> vm.openCovers()
                            WorkspaceDestination.TRANSFERS -> vm.openTransfer()
                            WorkspaceDestination.SETTINGS -> vm.openConfig()
                        }
                    }
                ) {

                    val settingsTravel = with(androidx.compose.ui.platform.LocalDensity.current) { 38.dp.roundToPx() }
                    val settingsReadingDirection =
                        if (androidx.compose.ui.platform.LocalLayoutDirection.current == androidx.compose.ui.unit.LayoutDirection.Ltr) 1 else -1
                    AnimatedContent(
                        targetState = screen,
                        transitionSpec = {
                            val fromSettings = initialState == Screen.CONFIG
                            val toSettings = targetState == Screen.CONFIG
                            val fromSettingsChild = initialState in setOf(Screen.SETTINGS, Screen.COVERS, Screen.EMULATOR)
                            val toSettingsChild = targetState in setOf(Screen.SETTINGS, Screen.COVERS, Screen.EMULATOR)
                            if (reducedMotion) fadeIn(tween(0)) togetherWith fadeOut(tween(0))
                            else if ((fromSettings && toSettingsChild) || (toSettings && fromSettingsChild)) {
                                val direction = if (fromSettings) 1 else -1
                                com.cremacloud.ui.workspacePanelMotion(direction * settingsReadingDirection, settingsTravel, settings = true)
                            } else if (initialState == Screen.LOCAL_LAN || targetState == Screen.LOCAL_LAN) {
                                fadeIn(tween(190)) togetherWith fadeOut(tween(135))
                            } else if (!vm.platformInfo.deviceType.isAndroid) {
                                (slideInHorizontally(tween(150)) { it / 32 } + fadeIn(tween(150))) togetherWith
                                    fadeOut(tween(100))
                            } else if (targetState.ordinal > initialState.ordinal) {
                                (slideInHorizontally { width -> width / 16 } + fadeIn(tween(190))) togetherWith
                                (slideOutHorizontally { width -> -width / 24 } + fadeOut(tween(110)))
                            } else {
                                (slideInHorizontally { width -> -width / 16 } + fadeIn(tween(190))) togetherWith
                                (slideOutHorizontally { width -> width / 24 } + fadeOut(tween(110)))
                            }
                        },
                        label = "screenTransition",
                        modifier = Modifier.fillMaxWidth().weight(1f).clipToBounds()
                    ) { currentScreen ->
                        WorkspacePageFrame(currentScreen, mobileWorkspace,
                            showBack = currentScreen != Screen.MODE_SELECT && !(currentScreen == Screen.COVERS && coverSelectionActive),
                            onBack = { vm.dismissAllIncoming(); vm.goBack() },
                            onOpenCovers = { vm.openCovers() }) {
                        CompositionLocalProvider(LocalSaveCovers provides downloadedCovers) {
                            when (currentScreen) {
                                Screen.SETTINGS -> SettingsScreen(viewModel = vm, launcherIconSettings = launcherIconSettings)
    
                                Screen.MODE_SELECT -> WorkspaceHome(
                                    desktop = !vm.platformInfo.deviceType.isAndroid,
                                    onLocal = vm::selectLocal,
                                    onCloud = vm::selectGoogleDrive,
                                    onSaves = vm::openEmulator,
                                    onTransfers = vm::openTransfer,
                                    onFiles = { showLocalFiles=true }, onSettings = vm::openConfig
                                )

                                Screen.CONFIG -> ConfigScreen(
                                    mobile = vm.platformInfo.deviceType.isAndroid,
                                    onBack = vm::goBack,
                                    currentName = deviceName,
                                    activeTheme = theme,
                                    uiMode = uiMode,
                                    onUiModeChange = vm::setUiMode,
                                    receiveAlways = receivePolicy.alwaysAccept,
                                    receiveSession = receivePolicy.sessionAccept,
                                    onReceiveAlwaysChange = { always ->
                                        vm.setReceiveAlwaysAccept(always)
                                        if (!always) vm.setSessionAccept(false)
                                    },
                                    onClearTransferHistory = {
                                        vm.clearTransferHistory(driveConnection.received.map { "backup:${it.id}" })
                                    },
                                    onRescanSharedFolder = vm::rescanSharedFolder,
                                    onOpenSavesFolder = vm::openSavesFolder,
                                    storageFolderLabel = storageFolderLabel,
                                    onPickStorageFolder = vm::pickStorageFolder,
                                    onOpenCovers = { vm.openCovers() },
                                    smartDownload = smartCoverDownload,
                                    onSmartDownloadChange = vm::setSmartCoverDownload,
                                    onOpenThemeSettings = vm::openSettings,
                                    onReplaySetup = { replaySetup = true },
                                    onOpenEmulator = { openEmulatorSettings = true; vm.openEmulator() },
                                    onSave = vm::updateDeviceName,
                                    driveConnection = driveConnection,
                                    onOpenDrive = vm::selectGoogleDrive,
                                    onNotify = { msg -> coroutineScope.launch { snackbarHostState.showSnackbar(msg) } }
                                )

                                Screen.EMULATOR -> EmulatorScreen(
                                    onGameIdentities = vm::downloadCoversForSaves,
                                    startInSettings = openEmulatorSettings,
                                    startInAccounts = openReceivedAccounts,
                                    driveConnection = driveConnection,
                                    onSendBackup = if (clientState.canTransferFiles || (serverState.isRunning && verifiedPeers.any { it.isReady }))
                                        vm::sendReceivedBackup else null,
                                    onNotify = { msg -> coroutineScope.launch { snackbarHostState.showSnackbar(msg) } }
                                )
    
                                Screen.CLOUD -> CloudMenu(
                                    onDrive = vm::selectGoogleDrive,
                                    onFiles = vm::openTransfer,
                                    onSaves = vm::openEmulator,
                                    decorated = vm.platformInfo.deviceType.isAndroid
                                )
    
                                Screen.GOOGLE_DRIVE -> DrivePanel(
                                    connection = driveConnection,
                                    mobile = vm.platformInfo.deviceType.isAndroid,
                                    deviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                    onOpenReceived = vm::openTransfer
                                )
    
                                Screen.COVERS -> CoversScreen(
                                    query = coversQuery,
                                    system = coversSystem,
                                    results = coversResults,
                                    catalogLoading = catalogLoading,
                                    catalogUnavailable = catalogUnavailable,
                                    onRetryCatalog = vm::refreshCoverCatalog,
                                    onCheckCatalogConnection = vm::checkCoverCatalogConnection,
                                    activityRequest = coverActivityRequest,
                                    requestedCover = requestedCover,
                                    onSelectionModeChange = { coverSelectionActive = it },
                                    onConsumeActivityRequest = {
                                        coverActivityRequest = 0
                                        requestedCover = null
                                    },
                                    allDownloaded = downloadedCovers,
                                    downloads = coverDownloads,
                                    status = coverStatus,
                                    onQueryChange = vm::updateCoversQuery,
                                    onSystemChange = vm::setCoversSystem,
                                    onDownloadTitle = vm::downloadCover,
                                    onDownloadVariants = vm::downloadCoverVariants,
                                    onDownloadAlternative = vm::downloadCoverAlternative,
                                    onDownloadMultiple = vm::downloadMultipleCovers,
                                    onDeleteCover = vm::deleteCover,
                                    onDeleteCovers = vm::deleteCovers,
                                    onDeleteAll = vm::deleteAllCoversFor,
                                    onChangeActiveCover = vm::changeActiveCover
                                )
    
                                Screen.LOCAL_TRANSPORT -> LocalTransportMenu(
                                    onUsb = vm::selectUsb,
                                    onLan = vm::selectLan,
                                    onBack = vm::goBack,
                                    usbConnected = workspaceDevices.count { it.usb },
                                    lanConnected = workspaceDevices.count { !it.usb }
                                )
    
                                Screen.LOCAL_USB -> UsbCableScreen(
                                    modifier = Modifier.fillMaxSize(),
                                    usbState = usbState,
                                    clientState = clientState,
                                    test = autoTest.takeIf {
                                        clientState.targetAddress.isBlank() || isUsbConnectionTarget(clientState.targetAddress)
                                    },
                                    verifiedPeers = verifiedPeers,
                                    onReconnectUsb = vm::reconnectUsb,
                                    onSetupAndroidToPc = vm::setupUsbAndroidToPc,
                                    onSetupPcToAndroid = vm::setupUsbPcToAndroid,
                                    onTestDetectedDevice = vm::testDetectedUsbDevice,
                                    onBack = vm::goBack,
                                    onClearTunnels = vm::clearUsbTunnels,
                                    onTargetChange = vm::updateTargetAddress,
                                    onMessageChange = vm::updatePacketMessage,
                                    onSizeSelect = vm::selectPayloadSize,
                                    onPing = vm::pingTarget,
                                    onSendPacket = vm::sendTestPacket,
                                    onRunAutoTest = vm::runAutoTest,
                                    onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                    onRefreshOutbox = vm::refreshServerOutbox,
                                    onDownloadOutbox = vm::requestDownload,
                                    onOpenTransfer = vm::openTransfer,
                                    localDeviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                    localDeviceType = vm.platformInfo.deviceType,
                                    advancedMode = uiMode == UiMode.ADVANCED
                                )
    
                                Screen.LOCAL_LAN -> LanPage(
                                    localName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                    localType = vm.platformInfo.deviceType,
                                    client = clientState.forLan(),
                                    server = serverState,
                                    lan = lan, actions = lanActions,
                                    onBack = { vm.dismissAllIncoming(); vm.goBack() },
                                    onDisconnect = { branch ->
                                        workspaceDevices.firstOrNull { it.address == branch.probeTarget && !it.usb }?.let {
                                            closeDevice = it
                                            showEndConnectionDialog = true
                                        }
                                    },
                                    onTransfer = vm::openTransfer,
                                    diagnostics = if (!vm.platformInfo.deviceType.isAndroid && uiMode == UiMode.ADVANCED) {
                                        {
                                            var showTools by remember { mutableStateOf(false) }
                                            TextButton(onClick = { showTools = !showTools }) {
                                                Text(if (showTools) tr("ui_ocultar_herramientas_avanzadas_75ca2f43") else tr("ui_herramientas_avanzadas_0abaad41"))
                                            }
                                            if (showTools) ServerClientWorkbench(
                                                modifier = Modifier.fillMaxWidth().height(620.dp),
                                                controlledTransfers = controlledTransfers.filter { it.link.equals("LAN",ignoreCase=true) },
                                                onTransferControl = vm::controlTransfer,
                                                serverState = serverState,
                                                deviceName = deviceName,
                                                portInput = portInput,
                                                clientState = clientState.forLan(),
                                                autoTest = autoTest.takeUnless { isUsbConnectionTarget(clientState.targetAddress) } ?: AutoTestUiState(),
                                                receivedPackets = receivedPackets,
                                                verifiedPeers = verifiedPeers.filterNot { isUsbConnectionTarget(it.peerIp) },
                                                onDeviceNameChange = vm::updateDeviceName,
                                                onPortChange = vm::updatePortInput,
                                                onToggleServer = vm::toggleServer,
                                                onRefreshIps = vm::refreshLocalIps,
                                                onClearPackets = vm::clearReceivedPackets,
                                                onTargetChange = vm::updateTargetAddress,
                                                onMessageChange = vm::updatePacketMessage,
                                                onSizeSelect = vm::selectPayloadSize,
                                                onDiscover = { vm.discoverLanServers() },
                                                onSelectDiscovered = { vm.acceptDiscoveredServer(it) },
                                                onPing = vm::pingTarget,
                                                onSendPacket = vm::sendTestPacket,
                                                onRunAutoTest = vm::runAutoTest,
                                                onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                                onRefreshOutbox = vm::refreshServerOutbox,
                                                onDownloadOutbox = vm::requestDownload,
                                                onOpenTransfer = vm::openTransfer,
                                                localDeviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                                localDeviceType = vm.platformInfo.deviceType,
                                                advancedMode = uiMode == UiMode.ADVANCED
                                            )
                                        }
                                    } else null
                                )
                                Screen.TRANSFER -> TransferScreen(
                                    centeredEmpty = !vm.platformInfo.deviceType.isAndroid,
                                    controlledTransfers = controlledTransfers,
                                    onTransferControl = vm::controlTransfer,
                                    modifier = Modifier.fillMaxSize(),
                                    clientState = clientState,
                                    history = (serverReceivedFiles + clientState.clientTransferredFiles + transferHistory)
                                        .distinctBy { it.id },
                                    hiddenHistory = hiddenHistory,
                                    driveConnection = driveConnection,
                                    deviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                    onSendBackup = if (clientState.canTransferFiles || (serverState.isRunning && verifiedPeers.any { it.isReady }))
                                        vm::sendReceivedBackup else null,
                                    serverRunning = serverState.isRunning,
                                    hostPeer = verifiedPeers.firstOrNull { it.isReady },
                                    localDeviceType = vm.platformInfo.deviceType,
                                    onShareFileForClients = vm::pickAndStageServerFile,
                                    onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                    onRefreshOutbox = vm::refreshServerOutbox,
                                    onDownloadOutbox = vm::requestDownload,
                                    onRemoveFromHistory = vm::removeFromHistory,
                                    onDeleteFile = vm::deleteFileAndRemove,
                                    onOpenConnections = vm::selectLocal,
                                    onOpenLocalFiles={showLocalFiles=true},
                                    onOpenErrors={selectedNotice=null;showIncidents=true}, errorCount=incidentCount,
                                    onOpenEmulator = { openEmulatorSettings = false; openReceivedAccounts = true; vm.openEmulator() },
                                    advancedMode = uiMode == UiMode.ADVANCED
                                )
                            }
                        }
                        }
                    }
                }
            }

            val pendingItem = pendingReceive
            if (pendingItem != null) {
                IncomingFileConsentDialog(
                    item = pendingItem,
                    onAcceptAlways = { vm.resolveReceive(ReceiveConsentChoice.ACCEPT_ALWAYS) },
                    onAcceptSession = { vm.resolveReceive(ReceiveConsentChoice.ACCEPT_ALWAYS_SESSION) },
                    onAcceptOnce = { vm.resolveReceive(ReceiveConsentChoice.ACCEPT_ONCE) },
                    onDeny = { vm.resolveReceive(ReceiveConsentChoice.DENY) }
                )
            }

            val currentIncoming = if (pendingItem == null) incomingQueue.firstOrNull() else null
            if (currentIncoming != null) {
                ArrivedFileDialog(
                    item = currentIncoming,
                    onAcceptOne = { vm.dismissIncoming(currentIncoming.id) },
                    onAcceptAll = vm::dismissAllIncoming,
                    onReject = { vm.dismissIncoming(currentIncoming.id, reject = true) }
                )
            }

            val notificationBubble = activeDisconnect?.let { event ->
                FloatingWorkspaceNotice(event.message, event.type, if (event.intentional) NoticeTone.INFO else NoticeTone.ERROR)
            } ?: activeNotice?.let { FloatingWorkspaceNotice(it, null, NoticeTone.ERROR) } ?: activeTransferNotice
            WorkspaceTransitionSound(notificationBubble) { previous, next ->
                if (previous == next || (next == null && showIncidents)) null
                else next?.tone?.arrival ?: noticeDepartureCue
            }
            AnimatedContent(targetState = notificationBubble,
                modifier = Modifier.align(Alignment.TopEnd).safeContentPadding().padding(top = 58.dp, end = 12.dp),
                contentAlignment = Alignment.TopEnd,
                transitionSpec = {
                    ((fadeIn(tween(185)) + slideInHorizontally(tween(225)) { it / 5 } +
                        androidx.compose.animation.scaleIn(tween(225), initialScale = .91f)) togetherWith
                        (fadeOut(tween(165)) + slideOutHorizontally(tween(190)) { it / 5 } +
                            androidx.compose.animation.scaleOut(tween(190), targetScale = .94f))).using(androidx.compose.animation.SizeTransform(clip = false))
                }, label = tr("ui_burbuja_de_aviso_cf8588b9")
            ) { bubble ->
                if (bubble != null) {
                    val (background, foreground) = noticeColors(bubble.tone, palette)
                    Surface(Modifier.widthIn(max = 340.dp).workspaceClickable {
                        when {
                            activeDisconnect?.message == bubble.message -> activeDisconnect = null
                            activeNotice == bubble.message -> activeNotice = null
                            activeTransferNotice == bubble -> activeTransferNotice = null
                        }
                        selectedNotice = bubble.key
                        showIncidents = true
                    }, shape = RoundedCornerShape(12.dp), color = background, contentColor = foreground) {
                        Row(Modifier.padding(10.dp), verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            val type = bubble.type
                            if (type != null) DeviceGlyph(type, Modifier.size(25.dp), foreground)
                            else InteriorGlyph(noticeIcon(bubble.tone), Modifier.size(20.dp), foreground)
                            Text(noticeText(bubble.message), maxLines = 3, overflow = TextOverflow.Ellipsis,
                                style = MaterialTheme.typography.bodySmall)
                        }
                    }
                }
            }

            SnackbarHost(
                hostState = snackbarHostState,
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .navigationBarsPadding()
            )

            if (showEndConnectionDialog && stillClosable) {
                AlertDialog(
                    onDismissRequest = { showEndConnectionDialog = false; closeDevice = null; closeAllUsb = null },
                    title = { Text(when (closeAllUsb) {
                        true -> tr("ui_cerrar_todos_los_tuneles_468b0b1d")
                        false -> tr("ui_cerrar_todas_las_conexiones_c3d0cdf3")
                        null -> tr("ui_finalizar_conexion_dc157d37")
                    }) },
                    text = {
                        Text(closeDevice?.let { tr("ui_se_cerrara_el_enlace_a27f937f") + it.transport + tr("ui_con_810451e7") + it.name + "." }
                            ?: if (closeAllUsb == true) tr("ui_se_cerraran_los_tuneles_fc52e122")
                            else tr("ui_se_cerraran_los_enlaces_daa882a2"))
                    },
                    confirmButton = {
                        TextButton(onClick = {
                            showEndConnectionDialog = false
                            val device = closeDevice
                            val transport = closeAllUsb
                            closeDevice = null
                            closeAllUsb = null
                            if (transport != null) vm.closeAllDockConnections(transport)
                            else if (device?.usb == true) vm.closeDockConnection(device.address)
                            else device?.let { lanActions.disconnect(it.address) }
                        }) {
                            Text(tr("ui_finalizar_e9de3306"), color = MaterialTheme.colorScheme.error)
                        }
                    },
                    dismissButton = {
                        TextButton(onClick = { showEndConnectionDialog = false; closeDevice = null; closeAllUsb = null }) {
                            Text(tr("ui_cancelar_c111e0ab"))
                        }
                    }
                )
            }
        }
    }
}

private data class FloatingWorkspaceNotice(val message: String, val type: DeviceType?, val tone: NoticeTone, val key: String = "text:" + message)

private fun noticeColors(tone: NoticeTone, colors: androidx.compose.material3.ColorScheme): Pair<Color, Color> = when (tone) {
    NoticeTone.SUCCESS -> colors.tertiaryContainer to colors.onTertiaryContainer
    NoticeTone.ERROR -> colors.errorContainer to colors.onErrorContainer
    NoticeTone.INFO -> colors.secondaryContainer to colors.onSecondaryContainer
}

private fun noticeIcon(tone: NoticeTone) = when (tone) {
    NoticeTone.SUCCESS -> InteriorIcon.CONFIRMAR
    NoticeTone.ERROR -> InteriorIcon.AVISOS
    NoticeTone.INFO -> InteriorIcon.INFO
}

@Composable
private fun FileConsentDialog(
    badgeIcon: ThemeIconKind,
    title: String,
    subtitle: String,
    filename: String,
    meta: String,
    onDismissRequest: () -> Unit,
    actions: @Composable ColumnScope.() -> Unit
) {
    AlertDialog(
        onDismissRequest = onDismissRequest,
        shape = RoundedCornerShape(26.dp),
        containerColor = MaterialTheme.colorScheme.surface,
        title = {
            Surface(
                color = MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.65f),
                shape = RoundedCornerShape(16.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(
                    modifier = Modifier.padding(14.dp),
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Box(
                        contentAlignment = Alignment.Center,
                        modifier = Modifier
                            .size(46.dp)
                            .clip(RoundedCornerShape(12.dp))
                            .background(MaterialTheme.colorScheme.primary)
                    ) {
                        ThemeIcon(
                            kind = badgeIcon,
                            modifier = Modifier.size(24.dp),
                            tint = MaterialTheme.colorScheme.onPrimary
                        )
                    }
                    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                        Text(
                            text = title,
                            style = MaterialTheme.typography.titleMedium,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = subtitle,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }
        },
        text = {
            Column(
                verticalArrangement = Arrangement.spacedBy(14.dp)
            ) {
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f),
                    shape = RoundedCornerShape(14.dp),
                    border = androidx.compose.foundation.BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(
                        modifier = Modifier.padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        Text(
                            text = tr("ui_archivo_6a2262aa"),
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Text(
                            text = filename,
                            style = MaterialTheme.typography.bodyLarge,
                            fontWeight = FontWeight.Bold,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis
                        )
                        Text(
                            text = meta,
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.primary
                        )
                    }
                }

                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)

                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    actions()
                }
            }
        },
        confirmButton = {},
        dismissButton = {}
    )
}

@Composable
private fun ConsentActionButton(
    label: String,
    onClick: () -> Unit,
    danger: Boolean = false,
    filled: Boolean = false
) {
    val container = when {
        filled && !danger -> MaterialTheme.colorScheme.primary
        danger -> MaterialTheme.colorScheme.errorContainer
        else -> MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.6f)
    }
    val content = when {
        filled && !danger -> MaterialTheme.colorScheme.onPrimary
        danger -> MaterialTheme.colorScheme.onErrorContainer
        else -> MaterialTheme.colorScheme.onSurface
    }
    Surface(
        onClick = onClick,
        color = container,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelLarge,
            fontWeight = FontWeight.SemiBold,
            color = content,
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp)
        )
    }
}

@Composable
private fun IncomingFileConsentDialog(
    item: OutboxFileSummary,
    onAcceptAlways: () -> Unit,
    onAcceptSession: () -> Unit,
    onAcceptOnce: () -> Unit,
    onDeny: () -> Unit
) {
    FileConsentDialog(
        badgeIcon = ThemeIconKind.SERVER,
        title = tr("ui_solicitud_de_archivo_45a52bb1"),
        subtitle = tr("ui_el_otro_dispositivo_quiere_bf34ccb2"),
        filename = item.filename,
        meta = tr("ui_pendiente_por_aceptar_8917ecb5", formatSizeForDialog(item.sizeBytes)),
        onDismissRequest = onDeny
    ) {
        ConsentActionButton(tr("ui_aceptar_esta_vez_01fd7861"), onAcceptOnce, filled = true)
        ConsentActionButton(tr("ui_aceptar_siempre_en_esta_0925b177"), onAcceptSession)
        ConsentActionButton(tr("ui_aceptar_siempre_2cf940b1"), onAcceptAlways)
        ConsentActionButton(tr("ui_denegar_6ffc33e8"), onDeny, danger = true)
    }
}

@Composable
private fun ArrivedFileDialog(
    item: TransferredFileRecord,
    onAcceptOne: () -> Unit,
    onAcceptAll: () -> Unit,
    onReject: () -> Unit
) {
    FileConsentDialog(
        badgeIcon = if (item.transport == PeerTransport.USB) ThemeIconKind.USB else ThemeIconKind.SERVER,
        title = tr("ui_archivo_entrante_09e3e2a0"),
        subtitle = tr("ui_recibido_de_27dc782d", item.peerDeviceName ?: tr("ui_otro_dispositivo_2dea0795")),
        filename = item.filename,
        meta = "${item.transport?.labelEs ?: tr("ui_conexion_local_c2ceb762")} · ${formatSizeForDialog(item.sizeBytes)}",
        onDismissRequest = onReject
    ) {
        ConsentActionButton(tr("ui_aceptar_este_27dfbbab"), onAcceptOne, filled = true)
        ConsentActionButton(tr("ui_aceptar_todos_bee9b198"), onAcceptAll)
        ConsentActionButton(tr("ui_rechazar_2b004c12"), onReject, danger = true)
    }
}

private fun formatSizeForDialog(bytes: Int): String {
    return when {
        bytes < 1024 -> "$bytes B"
        bytes < 1024 * 1024 -> "${bytes / 1024} KB"
        bytes < 1024L * 1024L * 1024L -> "${String.format(Locale.ROOT, "%.1f", bytes / (1024f * 1024f))} MB"
        else -> "${String.format(Locale.ROOT, "%.2f", bytes / (1024f * 1024f * 1024f))} GB"
    }
}

private fun Screen.workspaceDestination(): WorkspaceDestination? = when (this) {
    Screen.MODE_SELECT -> WorkspaceDestination.HOME
    Screen.LOCAL_TRANSPORT, Screen.LOCAL_LAN, Screen.LOCAL_USB -> WorkspaceDestination.CONNECTIONS
    Screen.CLOUD, Screen.GOOGLE_DRIVE -> WorkspaceDestination.CLOUD
    Screen.TRANSFER -> WorkspaceDestination.TRANSFERS
    Screen.COVERS -> WorkspaceDestination.COVERS
    Screen.EMULATOR -> WorkspaceDestination.LIBRARY
    Screen.CONFIG, Screen.SETTINGS -> WorkspaceDestination.SETTINGS
}

@Composable
private fun WorkspaceLayout(
    screen: Screen,
    wallpaper: Modifier,
    compactNavigation: Boolean,
    destinations: List<WorkspaceDestination>,
    onBottomBarSurface: ((Boolean?) -> Unit)?,
    activity: @Composable (((Int) -> Unit)?) -> Unit,
    onNavigate: (WorkspaceDestination) -> Unit,
    content: @Composable ColumnScope.() -> Unit
) {
    val palette = MaterialTheme.colorScheme
    val selected = screen.workspaceDestination()
    val fusedBar = compactNavigation && destinations.isNotEmpty()
    val lightNavSurface = palette.surface.luminance() > .42f
    androidx.compose.runtime.DisposableEffect(fusedBar, lightNavSurface, onBottomBarSurface) {
        onBottomBarSurface?.invoke(lightNavSurface.takeIf { fusedBar })
        onDispose { onBottomBarSurface?.invoke(null) }
    }
    val safe = if (fusedBar) Modifier.windowInsetsPadding(WindowInsets.safeContent.only(WindowInsetsSides.Top + WindowInsetsSides.Horizontal))
        else Modifier.safeContentPadding()
    BoxWithConstraints(Modifier.fillMaxSize().then(wallpaper).then(safe)
        .then(if (fusedBar) Modifier.imePadding() else Modifier)) {
        val mobile = compactNavigation
        val wide = maxWidth >= 760.dp
        val density = androidx.compose.ui.platform.LocalDensity.current
        var headerPx by remember { mutableStateOf(0) }
        val headerSpace = with(density) { headerPx.toDp().coerceAtLeast(48.dp) }
        val sidebarWidth = (maxWidth * .16f).coerceIn(140.dp, 190.dp)
        Column(Modifier.fillMaxSize().padding(top = headerSpace)) {
            Row(Modifier.weight(1f).fillMaxWidth()) {
                if (!mobile && destinations.isNotEmpty()) WorkspaceSidebar(destinations, selected, onNavigate,
                    Modifier.width(sidebarWidth).fillMaxHeight().padding(start = 16.dp, top = 12.dp, bottom = 14.dp))
                Column(Modifier.weight(1f).fillMaxSize()) { content() }
            }
            if (mobile && destinations.isNotEmpty()) WorkspaceBottomNav(destinations, selected, onNavigate, Modifier.fillMaxWidth())
        }
        // The activity host is deliberately a sibling of the animated page content, never keyed to screen.
        WorkspaceNotchHost {
            activity { height -> headerPx = height }
        }
    }
}

@Composable
private fun WorkspacePageFrame(screen: Screen, mobile: Boolean, showBack: Boolean, onBack: () -> Unit,
    onOpenCovers: () -> Unit, body: @Composable () -> Unit) {
    val page = screen.notchPage()
    val selected = screen.workspaceDestination()
    Column(Modifier.fillMaxSize().padding(horizontal = if (mobile && screen == Screen.LOCAL_LAN) 5.dp else if (mobile) 14.dp else 24.dp)) {
        if (screen !in setOf(Screen.LOCAL_LAN, Screen.LOCAL_TRANSPORT, Screen.LOCAL_USB, Screen.CONFIG)) {
            WorkspaceSectionHeader(page.title, page.subtitle, selected?.icon ?: InteriorIcon.INICIO,
                Modifier.padding(top = 13.dp, bottom = 9.dp), onBack = onBack.takeIf { showBack },
                actionIcon = InteriorIcon.GALERIA.takeIf { screen == Screen.EMULATOR },
                actionLabel = tr("ui_abrir_caratulas_3321b2d8"), onAction = onOpenCovers.takeIf { screen == Screen.EMULATOR })
        }
        Box(Modifier.weight(1f).fillMaxWidth()) { body() }
    }
}

@Composable
private fun ConnectionCard(
    title: String,
    subtitle: String,
    icon: ThemeIconKind,
    onClick: () -> Unit,
    modifier: Modifier
) {
    val palette = MaterialTheme.colorScheme
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val shape = RoundedCornerShape(24.dp)
    val accent = if (icon == ThemeIconKind.LAN) palette.primary else palette.tertiary
    val background = if (icon == ThemeIconKind.LAN) palette.primaryContainer else palette.tertiaryContainer
    val foreground = if (icon == ThemeIconKind.LAN) palette.onPrimaryContainer else palette.onTertiaryContainer
    val card = modifier.heightIn(min = 172.dp)
    Surface(
        onClick = onClick,
        modifier = if (aero) card.shadow(9.dp, shape, spotColor = accent) else card,
        shape = shape,
        color = background,
        contentColor = foreground,
        border = androidx.compose.foundation.BorderStroke(
            1.dp, if (aero) Color.White.copy(alpha = .65f) else palette.outlineVariant
        )
    ) {
        Box {
            if (aero) Canvas(Modifier.matchParentSize()) {
                drawRect(Brush.verticalGradient(
                    0f to Color.White.copy(alpha = .38f),
                    .48f to Color.Transparent,
                    1f to accent.copy(alpha = .23f)
                ))
                drawOval(Color.White.copy(alpha = .20f),
                    topLeft = Offset(-size.width * .15f, -size.height * .46f),
                    size = Size(size.width * 1.30f, size.height * .96f))
                val center = Offset(size.width / 2, size.height * .51f)
                drawCircle(Brush.radialGradient(
                    listOf(Color.White.copy(alpha = .56f), Color.Transparent),
                    center = center, radius = size.height * .52f
                ), radius = size.height * .52f, center = center)
                for (index in 0..2) {
                    drawCircle(Color.White.copy(alpha = .25f),
                        radius = (3 + 2 * index).dp.toPx(),
                        center = Offset(size.width * (.11f + index * .07f), size.height * (.70f - index * .13f)))
                }
            }
            WorkspaceCornerPattern(WorkspaceMotif.CLOUD, foreground, Modifier.matchParentSize())
            Column(
                Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 12.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Text(title, style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold, textAlign = TextAlign.Center)
                ThemeIcon(icon, Modifier.size(84.dp), foreground)
                Text(subtitle, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
            }
        }
    }
}

@Composable
private fun WorkspaceTile(
    title: String,
    detail: String,
    icon: ThemeIconKind,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    primary: Boolean = false
) {
    val palette = MaterialTheme.colorScheme
    Surface(
        onClick = onClick, modifier = modifier,
        shape = RoundedCornerShape(if (primary) 20.dp else 13.dp),
        color = if (primary) palette.primaryContainer else palette.surface,
        contentColor = if (primary) palette.onPrimaryContainer else palette.onSurface,
        border = if (primary) null else androidx.compose.foundation.BorderStroke(1.dp, palette.outlineVariant)
    ) {
        Box {
            if (primary) WorkspaceCornerPattern(WorkspaceMotif.CLOUD, palette.onPrimaryContainer, Modifier.matchParentSize())
            Column(
                Modifier.padding(horizontal = if (primary) 19.dp else 12.dp, vertical = if (primary) 18.dp else 12.dp),
                verticalArrangement = Arrangement.spacedBy(if (primary) 7.dp else 3.dp)
            ) {
                if (primary) {
                    ThemeIcon(icon, Modifier.size(28.dp), palette.onPrimaryContainer)
                    Spacer(Modifier.height(3.dp))
                }
                Text(title, style = if (primary) MaterialTheme.typography.headlineSmall else MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                Text(detail, style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
            }
        }
    }
}

private fun connectedForTransport(usb: Boolean, client: ClientUiState, peers: List<VerifiedPeer>): Int {
    val linked = peers.filter { it.isReady && isUsbConnectionTarget(it.peerIp) == usb }
        .map { it.peerName.trim().lowercase() to it.peerDeviceType }.toSet()
    val clientName = client.remoteDeviceName?.takeIf { it.isNotBlank() } ?: client.verifiedServerLabel
    val hasClient = client.isConnectionVerified && isUsbConnectionTarget(client.targetAddress) == usb
    return linked.size + if (hasClient && linked.none { it.first == clientName?.trim()?.lowercase() && it.second == client.remoteDeviceType }) 1 else 0
}

@Composable
private fun DeviceConnectionHeader(title: String, subtitle: String, icon: InteriorIcon, onBack: () -> Unit) {
    WorkspaceSectionHeader(title, subtitle, icon, Modifier.padding(top = 13.dp), onBack = onBack)
}

@Composable
private fun LocalTransportMenu(
    onUsb: () -> Unit, onLan: () -> Unit, onBack: () -> Unit, usbConnected: Int, lanConnected: Int
) {
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val wide = maxWidth >= 710.dp
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 18.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)) {
            item {
                DeviceConnectionHeader(tr("ui_conexiones_bf843eaa"), tr("ui_vincula_tus_dispositivos_por_f07645ae"),
                    InteriorIcon.LAN, onBack)
            }
            if (wide) item {
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    DeviceTransportCard(false, lanConnected, onLan, Modifier.weight(1f))
                    DeviceTransportCard(true, usbConnected, onUsb, Modifier.weight(1f))
                }
            } else {
                item { DeviceTransportCard(false, lanConnected, onLan, Modifier.fillMaxWidth()) }
                item { DeviceTransportCard(true, usbConnected, onUsb, Modifier.fillMaxWidth()) }
            }
        }
    }
}

@Composable
private fun DeviceTransportCard(usb: Boolean, count: Int, onOpen: () -> Unit, modifier: Modifier) {
    val colors = MaterialTheme.colorScheme
    val title = if (usb) "USB" else "LAN"
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val shape = RoundedCornerShape(20.dp)
    val accent = colors.tertiary
    val fill = colors.tertiaryContainer
    val ink = colors.onTertiaryContainer
    val actionFill = colors.tertiary
    val actionInk = colors.onTertiary
    Surface(onClick = com.cremacloud.ui.workspaceSoundAction(WorkspaceCue.OPEN, onOpen),
        modifier = if (aero) modifier.shadow(8.dp, shape, spotColor = accent) else modifier,
        shape = shape, color = fill, contentColor = ink,
        border = androidx.compose.foundation.BorderStroke(1.dp,
            if (aero) lerp(colors.outlineVariant, Color.White, .55f) else colors.outlineVariant)) {
        Box {
            if (aero) Canvas(Modifier.matchParentSize()) {
                drawRect(Brush.verticalGradient(
                    0f to Color.White.copy(alpha = .19f),
                    .42f to Color.Transparent,
                    1f to accent.copy(alpha = .14f)
                ))
                drawOval(Color.White.copy(alpha = .13f),
                    topLeft = Offset(-size.width * .16f, -size.height * .63f),
                    size = Size(size.width * 1.32f, size.height))
                for (index in 0..2) drawCircle(
                    Color.White.copy(alpha = .15f - index * .02f),
                    radius = (6 + 5 * index).dp.toPx(),
                    center = Offset(size.width * (.93f - index * .09f), size.height * (.24f + index * .08f))
                )
            }
            WorkspaceCornerPattern(
                if (usb) WorkspaceMotif.USB else WorkspaceMotif.LINK, ink, Modifier.matchParentSize()
            )
            Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                    Surface(color = ink.copy(alpha = .09f), shape = RoundedCornerShape(9.dp)) {
                        InteriorGlyph(if (usb) InteriorIcon.USB else InteriorIcon.LAN,
                            Modifier.padding(8.dp).size(20.dp), ink)
                    }
                    Surface(color = ink.copy(alpha = .09f), shape = RoundedCornerShape(8.dp)) {
                        Text(if (usb) tr("ui_cable_de_datos_c08ce1cc") else tr("ui_red_local_c9878d5a"),
                            Modifier.padding(horizontal = 8.dp, vertical = 4.dp),
                            style = MaterialTheme.typography.labelSmall, color = ink)
                    }
                }
                DeviceTransportIllustration(usb, ink, accent, aero,
                    Modifier.fillMaxWidth().height(84.dp).clip(RoundedCornerShape(13.dp))
                        .background(ink.copy(alpha = .05f)))
                Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                Text(if (usb) tr("ui_prueba_y_revisa_cada_d512dafe") else tr("ui_busca_equipos_y_revisa_07261c8c"),
                    style = MaterialTheme.typography.bodySmall)
                HorizontalDivider(color = ink.copy(alpha = .19f))
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(7.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text(if (count == 1) tr("ui_equipo_conectado_ebabaa71") else tr("ui_equipos_conectados_ea49c19d", count),
                        Modifier.weight(1f), style = MaterialTheme.typography.labelSmall)
                    Box(Modifier.clip(RoundedCornerShape(10.dp)).background(actionFill)
                        .then(if (aero) Modifier.background(Brush.verticalGradient(
                            listOf(Color.White.copy(alpha = .16f), Color.Transparent))) else Modifier)
                        .padding(horizontal = 10.dp, vertical = 7.dp)) {
                        Text(tr("ui_abrir_b1a8e993", title), color = actionInk,
                            style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.SemiBold)
                    }
                }
            }
        }
    }
}

@Composable
private fun DeviceTransportIllustration(usb: Boolean, tint: Color, accent: Color, aero: Boolean, modifier: Modifier) {
    Canvas(modifier) {
        val cx = size.width / 2f
        val cy = size.height / 2f
        val thin = 1.4.dp.toPx()
        if (usb) {
            val span = minOf(size.width * .29f, 115.dp.toPx())
            val left = cx - span
            val right = cx + span
            val plug = minOf(29.dp.toPx(), span * .40f)
            val y0 = cy - 11.dp.toPx()
            val y1 = cy + 11.dp.toPx()
            val rounding = androidx.compose.ui.geometry.CornerRadius(4.dp.toPx())
            val track = Path().apply {
                moveTo(left + plug, y0)
                cubicTo(cx - span * .10f, y0, cx - span * .21f, y1, cx + span * .21f, y1)
                cubicTo(cx + span * .64f, y1, right - plug * 1.19f, y1, right - plug, y1)
            }
            drawPath(track, tint.copy(alpha = .12f), style = Stroke(9.dp.toPx(), cap = StrokeCap.Round))
            drawPath(track, tint, style = Stroke(3.dp.toPx(), cap = StrokeCap.Round))
            drawPath(track, accent.copy(alpha = if (aero) .8f else .52f),
                style = Stroke(1.25.dp.toPx(), cap = StrokeCap.Round))
            for (dir in listOf(-1, 1)) {
                val y = if (dir < 0) y0 else y1
                val x = if (dir < 0) left else right - plug
                val body = Size(plug, 23.dp.toPx())
                val position = Offset(x, y - body.height / 2)
                if (aero) drawRoundRect(Color.White.copy(alpha = .29f), position, body, rounding)
                drawRoundRect(tint.copy(alpha = .15f), position, body, rounding)
                drawRoundRect(tint, position, body, rounding, style = Stroke(thin))
                val contactW = 8.dp.toPx()
                val contactH = (if (dir < 0) 15 else 9).dp.toPx()
                val contactX = if (dir < 0) x - contactW else x + plug
                drawRoundRect(tint.copy(alpha = .38f), Offset(contactX, y - contactH / 2),
                    Size(contactW, contactH), androidx.compose.ui.geometry.CornerRadius(2.dp.toPx()))
                drawCircle(tint, 2.dp.toPx(), Offset(x + plug / 2, y))
            }
        } else {
            val source = Offset(cx, cy - 6.dp.toPx())
            val line = androidx.compose.ui.graphics.PathEffect.dashPathEffect(floatArrayOf(2.dp.toPx(), 4.dp.toPx()))
            for (delta in listOf(-45.dp.toPx(), 0f, 45.dp.toPx())) {
                val end = Offset(cx + delta, cy + (if (delta == 0f) 19.dp.toPx() else 12.dp.toPx()))
                drawLine(tint.copy(alpha = .65f), source, end, thin, pathEffect = line)
                drawCircle(tint, 5.dp.toPx(), end, style = androidx.compose.ui.graphics.drawscope.Stroke(thin))
            }
            drawRoundRect(tint, topLeft = source - Offset(13.dp.toPx(), 8.dp.toPx()), size = Size(26.dp.toPx(), 12.dp.toPx()),
                cornerRadius = androidx.compose.ui.geometry.CornerRadius(3.dp.toPx()), style = androidx.compose.ui.graphics.drawscope.Stroke(thin))
        }
    }
}


@Composable
private fun CloudMenu(onDrive: () -> Unit, onFiles: () -> Unit, onSaves: () -> Unit, decorated: Boolean) {
    if (decorated) {
        ConnectionMenu {
            item {
                ConnectionCard(tr("ui_google_drive_07c2964c"), tr("ui_sube_y_recupera_tus_e33cc0d5"),
                    ThemeIconKind.DRIVE, onDrive, Modifier.fillMaxWidth())
            }
            item { TransferShortcut(onFiles) }
            item { SavesShortcut(onSaves) }
        }
        return
    }

    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text(tr("ui_nube_236ab8ed"), style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
        WorkspaceTile(tr("ui_google_drive_07c2964c"), tr("ui_sube_y_recupera_tus_e33cc0d5"),
            ThemeIconKind.DRIVE, onDrive, Modifier.fillMaxWidth(), primary = true)
    }
}

@Composable
private fun ConnectionMenu(content: androidx.compose.foundation.lazy.LazyListScope.() -> Unit) {
    LazyColumn(
        Modifier.fillMaxSize(),
        contentPadding = PaddingValues(top = 8.dp, bottom = 14.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
        content = content
    )
}

@Composable
private fun TransferShortcut(onClick: () -> Unit) {
    MenuShortcut(tr("ui_transferencias_89c62623"), tr("ui_envios_y_recibidos_b243d96a"), ThemeIconKind.DRIVE, onClick)
}

@Composable
private fun SavesShortcut(onClick: () -> Unit) {
    MenuShortcut(tr("ui_partidas_64f94394"), tr("ui_partidas_guardadas_en_emuladores_d257f432"), ThemeIconKind.PLAY, onClick)
}

@Composable
private fun MenuShortcut(title: String, subtitle: String, icon: ThemeIconKind, onClick: () -> Unit) {
    val palette = MaterialTheme.colorScheme
    Surface(
        onClick = onClick,
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(16.dp),
        color = palette.surface,
        border = androidx.compose.foundation.BorderStroke(1.dp, palette.outlineVariant)
    ) {
        Box {
            WorkspaceCornerPattern(if (icon == ThemeIconKind.PLAY) WorkspaceMotif.LIBRARY else WorkspaceMotif.TRANSFERS,
                palette.primary, Modifier.matchParentSize())
            Row(
                Modifier.padding(horizontal = 16.dp, vertical = 12.dp),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                ThemeIcon(icon, Modifier.size(38.dp), palette.primary)
                Column(Modifier.weight(1f)) {
                    Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    Text(subtitle, style = MaterialTheme.typography.bodySmall, color = palette.onSurfaceVariant)
                }
            }
        }
    }
}

@Composable
private fun TwoWayHandshakeVisualizer(
    localDeviceName: String,
    localDeviceType: DeviceType,
    remoteDeviceName: String,
    remoteDeviceType: DeviceType? = null,
    isConnectionVerified: Boolean = false,
    isTesting: Boolean = false,
    modifier: Modifier = Modifier
) {
    val actualRemoteType = remoteDeviceType ?: when (localDeviceType) {
        DeviceType.WINDOWS_CEMU -> DeviceType.ANDROID_CEMU
        else -> DeviceType.WINDOWS_CEMU
    }

    val displayRemote = remoteDeviceName.ifBlank { tr("ui_dispositivo_remoto_fdd5e5b1") }

    val infiniteTransition = rememberInfiniteTransition(label = "handshake")

    val outgoingProgress by infiniteTransition.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(
            animation = tween(1200, easing = androidx.compose.animation.core.LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "outgoingProgress"
    )

    val responseProgress by infiniteTransition.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(
            animation = tween(1200, easing = androidx.compose.animation.core.LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "responseProgress"
    )

    Surface(
        color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f),
        shape = RoundedCornerShape(16.dp),
        border = androidx.compose.foundation.BorderStroke(
            1.dp,
            if (isConnectionVerified) MaterialTheme.colorScheme.tertiary.copy(alpha = 0.4f) else MaterialTheme.colorScheme.outlineVariant
        ),
        modifier = modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                // Dispositivo local (este dispositivo) siempre a la izquierda
                DeviceEndpointColumn(
                    deviceName = localDeviceName,
                    deviceType = localDeviceType,
                    badge = tr("ui_este_dispositivo_2ec91ac1"),
                    badgeEmphasized = true
                )

                Box(
                    modifier = Modifier
                        .weight(1f)
                        .height(44.dp)
                        .padding(horizontal = 10.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Canvas(modifier = Modifier.fillMaxSize()) {
                        val centerY = size.height / 2f
                        val strokeWidth = 3.dp.toPx()

                        drawLine(
                            color = if (isConnectionVerified) Color(0xFF3E7C5B) else Color(0xFF8C7A68).copy(alpha = 0.5f),
                            start = Offset(0f, centerY),
                            end = Offset(size.width, centerY),
                            strokeWidth = strokeWidth,
                            cap = StrokeCap.Round
                        )

                        if (isTesting || isConnectionVerified) {
                            // Paquete de salida: local (izquierda) -> destino (derecha)
                            val outX = size.width * outgoingProgress
                            drawCircle(
                                color = Color(0xFF4E2A12),
                                radius = 5.dp.toPx(),
                                center = Offset(outX, centerY - 6.dp.toPx())
                            )
                            drawCircle(
                                color = Color(0xFFEBC9A6),
                                radius = 2.5f.dp.toPx(),
                                center = Offset(outX, centerY - 6.dp.toPx())
                            )

                            // Respuesta: destino (derecha) -> local (izquierda)
                            val inX = size.width * (1f - responseProgress)
                            drawCircle(
                                color = Color(0xFF3E7C5B),
                                radius = 5.dp.toPx(),
                                center = Offset(inX, centerY + 6.dp.toPx())
                            )
                            drawCircle(
                                color = Color(0xFF97D9B5),
                                radius = 2.5f.dp.toPx(),
                                center = Offset(inX, centerY + 6.dp.toPx())
                            )
                        }
                    }
                }

                // Dispositivo remoto (destino) a la derecha
                DeviceEndpointColumn(
                    deviceName = displayRemote,
                    deviceType = actualRemoteType,
                    badge = tr("ui_destino_bd2fd927"),
                    badgeEmphasized = false
                )
            }

            Surface(
                color = if (isConnectionVerified) {
                    MaterialTheme.colorScheme.tertiaryContainer.copy(alpha = 0.6f)
                } else if (isTesting) {
                    MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.6f)
                } else {
                    MaterialTheme.colorScheme.surface.copy(alpha = 0.6f)
                },
                shape = RoundedCornerShape(20),
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(
                    modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp),
                    horizontalArrangement = Arrangement.Center,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = when {
                            isConnectionVerified -> tr("ui_enlace_bidireccional_verificado_9678ba2a", localDeviceName, displayRemote)
                            isTesting -> tr("ui_envia_verifica_y_responde_a15fab41", localDeviceName, displayRemote)
                            else -> tr("ui_prueba_de_enlace_bidireccional_cf11ccb0")
                        },
                        style = MaterialTheme.typography.labelSmall,
                        fontWeight = FontWeight.Bold,
                        color = if (isConnectionVerified) {
                            MaterialTheme.colorScheme.onTertiaryContainer
                        } else {
                            MaterialTheme.colorScheme.onPrimaryContainer
                        }
                    )
                }
            }
        }
    }
}

@Composable
private fun DeviceEndpointColumn(
    deviceName: String,
    deviceType: DeviceType,
    badge: String,
    badgeEmphasized: Boolean
) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        DeviceGlyph(
            deviceType = deviceType,
            modifier = Modifier.size(34.dp),
            tint = deviceAccent(deviceType, local = badgeEmphasized)
        )
        Spacer(Modifier.height(4.dp))
        Text(
            text = deviceName,
            style = MaterialTheme.typography.labelMedium,
            fontWeight = FontWeight.Bold,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
        Surface(
            color = if (badgeEmphasized) {
                MaterialTheme.colorScheme.primaryContainer
            } else {
                MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.7f)
            },
            shape = RoundedCornerShape(50)
        ) {
            Text(
                text = badge,
                style = MaterialTheme.typography.labelSmall,
                fontWeight = FontWeight.SemiBold,
                color = if (badgeEmphasized) {
                    MaterialTheme.colorScheme.onPrimaryContainer
                } else {
                    MaterialTheme.colorScheme.onSecondaryContainer
                },
                modifier = Modifier.padding(horizontal = 8.dp, vertical = 2.dp)
            )
        }
    }
}

@Composable
private fun SimpleConnectionDashboard(
    title: String,
    subtitle: String,
    isConnected: Boolean,
    connectedDeviceLabel: String?,
    connectedDeviceType: DeviceType? = null,
    selfDeviceName: String,
    selfDeviceType: DeviceType,
    onOpenTransfer: () -> Unit,
    onQuickTest: () -> Unit,
    icon: ThemeIconKind = ThemeIconKind.USB,
    isTesting: Boolean = false,
    canTest: Boolean = true,
    diagnostics: (@Composable () -> Unit)? = null
) {
    val safeRemote = connectedDeviceLabel?.takeIf { it.isNotBlank() } ?: tr("ui_dispositivo_remoto_fdd5e5b1")
    Card(
        colors = CardDefaults.cardColors(
            containerColor = if (isConnected) {
                MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.45f)
            } else {
                MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
            }
        ),
        shape = RoundedCornerShape(20.dp),
        border = androidx.compose.foundation.BorderStroke(
            1.dp,
            if (isConnected) MaterialTheme.colorScheme.primary.copy(alpha = 0.3f) else MaterialTheme.colorScheme.outlineVariant
        ),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Surface(
                        color = if (isConnected) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.surfaceVariant,
                        shape = CircleShape,
                        modifier = Modifier.size(36.dp)
                    ) {
                        Box(contentAlignment = Alignment.Center) {
                            if (isConnected) {
                                Text(
                                    text = "✓",
                                    style = MaterialTheme.typography.titleMedium,
                                    fontWeight = FontWeight.Bold,
                                    color = MaterialTheme.colorScheme.onTertiary
                                )
                            } else {
                                ThemeIcon(
                                    kind = icon,
                                    modifier = Modifier.size(20.dp),
                                    tint = MaterialTheme.colorScheme.onSurfaceVariant
                                )
                            }
                        }
                    }
                    Column {
                        Text(
                            text = title,
                            style = MaterialTheme.typography.titleMedium,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = when {
                                isTesting -> tr("ui_verificando_conexion_7ba73318")
                                isConnected -> tr("ui_conectado_dccab218", safeRemote)
                                else -> tr("ui_listo_para_conectar_dfdfbc59")
                            },
                            style = MaterialTheme.typography.labelMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = if (isConnected) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }

            Text(
                text = subtitle,
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )

            TwoWayHandshakeVisualizer(
                localDeviceName = selfDeviceName,
                localDeviceType = selfDeviceType,
                remoteDeviceName = safeRemote,
                remoteDeviceType = connectedDeviceType,
                isConnectionVerified = isConnected,
                isTesting = isTesting
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Button(
                    onClick = onOpenTransfer,
                    enabled = isConnected,
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF296D50), contentColor = Color.White),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        ShareGlyph(modifier = Modifier.size(18.dp), tint = LocalContentColor.current)
                        Text(tr("ui_enviar_y_recibir_fca86f81"), fontWeight = FontWeight.Bold)
                    }
                }
                Button(
                    onClick = onQuickTest,
                    enabled = canTest && !isTesting,
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF664796), contentColor = Color.White),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        ActionLabel(ThemeIconKind.CHECK, if (isTesting) tr("ui_probando_f0842ce3") else tr("ui_probar_conexion_9567522c"))
                    }
                }
            }

            diagnostics?.invoke()
        }
    }
}

@Composable
private fun ActionLabel(icon: ThemeIconKind, title: String) {
    Row(horizontalArrangement = Arrangement.spacedBy(7.dp), verticalAlignment = Alignment.CenterVertically) {
        ThemeIcon(kind = icon, modifier = Modifier.size(18.dp), tint = LocalContentColor.current)
        Text(title)
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun SimpleLan(
    server: LocalServerState,
    client: ClientUiState,
    autoTest: AutoTestUiState,
    peer: VerifiedPeer?,
    localName: String,
    localType: DeviceType,
    toggleServer: () -> Unit,
    discover: () -> Unit,
    changeTarget: (String) -> Unit,
    test: () -> Unit,
    connect: (DiscoveredServer) -> Unit,
    transfer: () -> Unit
) {
    var manual by remember { mutableStateOf(false) }
    var address by remember { mutableStateOf("") }
    val selected = client.discoveredServers.firstOrNull { "${it.host}:${it.port}" == client.targetAddress }
    val remoteType = client.remoteDeviceType ?: peer?.peerDeviceType ?: selected?.deviceType
    val remote = client.verifiedServerLabel ?: peer?.let { it.peerDeviceType.displayName(it.peerName) }
        ?: selected?.let { it.deviceType.displayName(it.deviceName) }
    val connected = client.canTransferFiles || peer != null

    val palette = MaterialTheme.colorScheme
    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(22.dp),
        color = palette.primaryContainer
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
            Text(tr("ui_red_local_7496a620"), style = MaterialTheme.typography.headlineSmall,
                fontWeight = FontWeight.Bold, color = palette.onPrimaryContainer)
            Text(
                server.lastError ?: if (server.isRunning)
                    server.localAddresses.firstOrNull()?.let { tr("ui_escuchando_en_3c48089c", it, server.port) } ?: tr("ui_servidor_en_escucha_6da58ce6")
                else tr("ui_servidor_local_detenido_ea82b435"),
                style = MaterialTheme.typography.bodyMedium,
                color = if (server.lastError != null) palette.error else palette.onPrimaryContainer
            )
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Button(onClick = toggleServer) {
                    ActionLabel(if (server.isRunning) ThemeIconKind.STOP else ThemeIconKind.PLAY,
                        if (server.isRunning) tr("ui_detener_servidor_db00b7d1") else tr("ui_iniciar_servidor_31babc63"))
                }
                OutlinedButton(onClick = transfer) { Text(tr("ui_transferencias_89c62623")) }
            }
        }
    }
    val connection: @Composable () -> Unit = {
        Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
            SimpleConnectionDashboard(
                title = tr("ui_conexion_lan_e08d1d99"),
                subtitle = client.targetAddress.takeIf { it.isNotBlank() }?.let { addr ->
                    val isSelf = server.localAddresses.any { addr.startsWith(it) } || addr.startsWith("127.0.0.1")
                    tr("ui_destino_lan_59ed9fe9", if (isSelf) tr("ui_ip_del_dispositivo_bd0410d6") else addr)
                } ?: tr("ui_conecta_equipos_en_la_b4148cb0"),
                isConnected = connected,
                connectedDeviceLabel = remote,
                connectedDeviceType = remoteType,
                selfDeviceName = localName,
                selfDeviceType = localType,
                onOpenTransfer = transfer,
                onQuickTest = {
                    if (client.targetAddress.isBlank()) {
                        address = ""
                        manual = true
                    } else test()
                },
                icon = ThemeIconKind.LAN,
                isTesting = client.isSending || autoTest.running,
                diagnostics = null
            )
        }
    }
    val discovery: @Composable () -> Unit = {
        LanDevices(client, discover, connect) {
            TextButton(onClick = { address = client.targetAddress; manual = true }) { Text(tr("ui_conectar_por_ip_f083c823")) }
        }
    }
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        if (maxWidth >= 760.dp) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Box(Modifier.weight(1f)) { discovery() }
                Box(Modifier.weight(1f)) { connection() }
            }
        } else {
            Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
                discovery()
                connection()
            }
        }
    }
    if (manual) ManualLanConnection(address, client.isSending, { manual = false }) {
        changeTarget(it)
        test()
    }
}

@Composable
internal fun ManualLanConnection(
    initialAddress: String,
    isConnecting: Boolean,
    onDismiss: () -> Unit,
    onConnect: (String) -> Unit
) {
    var address by remember { mutableStateOf(initialAddress) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(tr("ui_conectar_por_ip_f083c823")) },
        text = {
            OutlinedTextField(
                value = address,
                onValueChange = { address = it },
                label = { Text(tr("ui_ip_o_ip_puerto_8b4ad497")) },
                placeholder = { Text("192.168.1.20") },
                singleLine = true
            )
        },
        confirmButton = {
            Button(enabled = address.isNotBlank() && !isConnecting, onClick = {
                onDismiss()
                onConnect(address.trim())
            }) { Text(tr("ui_conectar_7765ef2d")) }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text(tr("ui_cancelar_c111e0ab")) } }
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun LanDevices(
    client: ClientUiState,
    onDiscover: () -> Unit,
    onConnect: (DiscoveredServer) -> Unit,
    manualConnection: (@Composable () -> Unit)? = null
) {
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text(tr("ui_dispositivos_cercanos_4b7e3c07"), Modifier.weight(1f), style = MaterialTheme.typography.titleLarge)
            Text(client.discoveredServers.size.toString(), style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.primary)
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = onDiscover, enabled = !client.isDiscovering) {
                ActionLabel(ThemeIconKind.SEARCH, if (client.isDiscovering) tr("ui_buscando_9870b9e5") else tr("ui_buscar_a62405e2"))
            }
            manualConnection?.invoke()
        }
        if (client.discoveredServers.isEmpty() && !client.isDiscovering) {
            Surface(Modifier.fillMaxWidth(), shape = RoundedCornerShape(14.dp),
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = .45f)) {
                Text(tr("ui_busca_dispositivos_en_la_4f47a40c"),
                    Modifier.padding(16.dp), style = MaterialTheme.typography.bodyMedium)
            }
        }
        client.discoveredServers.forEach { device ->
            val endpoint = "${device.host}:${device.port}"
            val selected = endpoint == client.targetAddress && client.isConnectionVerified
            val color = deviceAccent(device.deviceType)
            Surface(
                onClick = { onConnect(device) },
                enabled = !selected && !client.isSending,
                color = color.copy(alpha = .12f),
                shape = RoundedCornerShape(12.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(
                    Modifier.padding(horizontal = 14.dp, vertical = 11.dp),
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    DeviceGlyph(device.deviceType, Modifier.size(27.dp), color)
                    Column(Modifier.weight(1f)) {
                        Text(device.deviceType.displayName(device.deviceName), style = MaterialTheme.typography.titleSmall)
                        Text(endpoint, style = MaterialTheme.typography.bodySmall)
                    }
                    Text(if (selected) tr("ui_conectado_ef40dbe4") else tr("ui_conectar_7765ef2d"), style = MaterialTheme.typography.labelLarge)
                }
            }
        }
    }
}



@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun ServerClientWorkbench(
    modifier: Modifier = Modifier,
    controlledTransfers: List<ControlledTransfer> = emptyList(),
    onTransferControl: (String,TransferControlAction) -> Unit = { _, _ -> },
    serverState: LocalServerState,
    deviceName: String,
    portInput: String,
    clientState: ClientUiState,
    autoTest: AutoTestUiState,
    receivedPackets: List<ReceivedTestPacket>,
    verifiedPeers: List<VerifiedPeer>,
    onDeviceNameChange: (String) -> Unit,
    onPortChange: (String) -> Unit,
    onToggleServer: () -> Unit,
    onRefreshIps: () -> Unit,
    onClearPackets: () -> Unit,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onDiscover: () -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onRunAutoTest: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onOpenTransfer: () -> Unit = {},
    localDeviceName: String,
    localDeviceType: DeviceType,
    advancedMode: Boolean = true
) {
    val contentModifier = if (advancedMode) modifier else modifier.verticalScroll(rememberScrollState())
    Column(
        modifier = contentModifier,
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        if (advancedMode && serverState.isRunning && serverState.port != CremaProtocol.DEFAULT_HTTP_PORT) {
            Text(
                tr("ui_usa_el_puerto_para_c1543996", CremaProtocol.DEFAULT_HTTP_PORT),
                style = MaterialTheme.typography.bodySmall
            )
        }
        if (!advancedMode) {
            SimpleLan(
                serverState, clientState, autoTest, verifiedPeers.firstOrNull { it.isReady }, localDeviceName,
                localDeviceType, onToggleServer, onDiscover, onTargetChange, onRunAutoTest,
                onSelectDiscovered, onOpenTransfer
            )
        } else {
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
                itemVerticalAlignment = Alignment.CenterVertically
            ) {
                Button(onClick = onOpenTransfer) {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                        ShareGlyph(Modifier.size(18.dp), LocalContentColor.current)
                        Text(tr("ui_enviar_y_recibir_fca86f81"))
                    }
                }
                Text(
                    if (clientState.isConnectionVerified) tr("ui_conexion_verificada_370748fe") else tr("ui_conexion_pendiente_eeeeb66a"),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            if(controlledTransfers.isNotEmpty()) {
                Column(Modifier.fillMaxWidth().heightIn(max=180.dp).verticalScroll(rememberScrollState()),
                    verticalArrangement=Arrangement.spacedBy(6.dp)) {
                    controlledTransfers.forEach { transfer ->
                        androidx.compose.runtime.key(transfer.id) {
                            ControlledTransferCard(transfer,onTransferControl,detailed=false)
                        }
                    }
                }
            }
            BoxWithConstraints(modifier = Modifier.fillMaxWidth().weight(1f)) {
                val isWide = maxWidth >= 860.dp
                if (isWide) {
                    Row(
                        modifier = Modifier.fillMaxSize(),
                        horizontalArrangement = Arrangement.spacedBy(16.dp)
                    ) {
                        ClientPanel(
                            modifier = Modifier.weight(1f).fillMaxHeight(),
                            clientState = clientState,
                            onTargetChange = onTargetChange,
                            onMessageChange = onMessageChange,
                            onSizeSelect = onSizeSelect,
                            onDiscover = onDiscover,
                            onSelectDiscovered = onSelectDiscovered,
                            onPing = onPing,
                            onSendPacket = onSendPacket,
                            onRunAutoTest = onRunAutoTest,
                            onPickAndUploadFile = onPickAndUploadFile,
                            onRefreshOutbox = onRefreshOutbox,
                            onDownloadOutbox = onDownloadOutbox,
                            advancedMode = true
                        )
                        ServerPanel(
                            modifier = Modifier.weight(1f).fillMaxHeight(),
                            serverState = serverState,
                            deviceName = deviceName,
                            portInput = portInput,
                            receivedPackets = receivedPackets,
                            verifiedPeers = verifiedPeers,
                            onDeviceNameChange = onDeviceNameChange,
                            onPortChange = onPortChange,
                            onToggleServer = onToggleServer,
                            onRefreshIps = onRefreshIps,
                            onClearPackets = onClearPackets
                        )
                    }
                } else {
                    var selectedTab by remember { mutableIntStateOf(1) }
                    Column(modifier = Modifier.fillMaxSize()) {
                        PrimaryTabRow(selectedTabIndex = selectedTab) {
                            Tab(
                                selected = selectedTab == 0,
                                onClick = { selectedTab = 0 },
                                text = {
                                    val badge = if (receivedPackets.isNotEmpty()) " (${receivedPackets.size})" else ""
                                    Text(tr("ui_servidor_c4593caa", badge))
                                }
                            )
                            Tab(
                                selected = selectedTab == 1,
                                onClick = { selectedTab = 1 },
                                text = {
                                    val okMark = if (clientState.isConnectionVerified) " ✓" else ""
                                    Text(tr("ui_dispositivos_57121d79", okMark))
                                }
                            )
                        }
                        Spacer(Modifier.height(10.dp))
                        if (selectedTab == 0) {
                            ServerPanel(
                                modifier = Modifier.fillMaxWidth().weight(1f),
                                serverState = serverState,
                                deviceName = deviceName,
                                portInput = portInput,
                                receivedPackets = receivedPackets,
                                verifiedPeers = verifiedPeers,
                                onDeviceNameChange = onDeviceNameChange,
                                onPortChange = onPortChange,
                                onToggleServer = onToggleServer,
                                onRefreshIps = onRefreshIps,
                                onClearPackets = onClearPackets
                            )
                        } else {
                            ClientPanel(
                                modifier = Modifier.fillMaxWidth().weight(1f),
                                clientState = clientState,
                                onTargetChange = onTargetChange,
                                onMessageChange = onMessageChange,
                                onSizeSelect = onSizeSelect,
                                onDiscover = onDiscover,
                                onSelectDiscovered = onSelectDiscovered,
                                onPing = onPing,
                                onSendPacket = onSendPacket,
                                onRunAutoTest = onRunAutoTest,
                                onPickAndUploadFile = onPickAndUploadFile,
                                onRefreshOutbox = onRefreshOutbox,
                                onDownloadOutbox = onDownloadOutbox,
                                advancedMode = true
                            )
                        }
                    }
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun UsbCableScreen(
    modifier: Modifier = Modifier,
    usbState: UsbBridgeState,
    clientState: ClientUiState,
    test: AutoTestUiState?,
    verifiedPeers: List<VerifiedPeer>,
    onReconnectUsb: () -> Unit,
    onSetupAndroidToPc: (String) -> Unit,
    onSetupPcToAndroid: (String) -> Unit,
    onTestDetectedDevice: (String) -> Unit,
    onBack: () -> Unit,
    onClearTunnels: (String) -> Unit,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onRunAutoTest: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onOpenTransfer: () -> Unit = {},
    localDeviceName: String,
    localDeviceType: DeviceType,
    advancedMode: Boolean = true
) {
    val usbPeer = verifiedPeers.firstOrNull { it.isReady && isUsbConnectionTarget(it.peerIp) }
    val usbClientReady = clientState.isConnectionVerified && isUsbConnectionTarget(clientState.targetAddress)
    val attached = usbPeer != null || usbClientReady
    val remoteName = usbPeer?.peerName ?: clientState.verifiedServerLabel.takeIf { usbClientReady }
    val remoteType = usbPeer?.peerDeviceType ?: clientState.remoteDeviceType.takeIf { usbClientReady }
    Column(
        modifier = modifier.verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        DeviceConnectionHeader("USB", tr("ui_conecta_y_revisa_tus_247a9520"), InteriorIcon.USB, onBack)
        UsbConnectionDiagram(
            localDeviceName, localDeviceType, remoteName, remoteType, attached,
            usbState.devices.filter { it.state == "device" && isPhysicalUsbSerial(it.serial) },
            usbState.isBusy || clientState.isSending || test?.running == true,
            test?.measurement, onRunAutoTest, onTestDetectedDevice
        )
        if (test?.running == true) {
            Row(Modifier.fillMaxWidth().padding(horizontal = 6.dp), verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(tr("ui_verificando_conexion_usb_6e0e8d9c"), style = MaterialTheme.typography.labelMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant)
                LinearProgressIndicator(Modifier.weight(1f))
            }
        } else if (test?.visible == true && test.error != null && test.noticeEligible && !attached) {
            Text(tr("ui_no_se_pudo_verificar_fabee379"),
                Modifier.padding(horizontal = 6.dp), style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.error)
        }
        if (!advancedMode) {
            if (usbState.isSupported) {
                UsbTunnelCard(
                    usbState = usbState,
                    onReconnect = onReconnectUsb,
                    onSetupAndroidToPc = onSetupAndroidToPc,
                    onSetupPcToAndroid = onSetupPcToAndroid,
                    onClearTunnels = onClearTunnels
                )
            }
        } else {
            ConnectionGuideCard(TransportKind.CABLE)

            if (usbState.isSupported) {
                UsbTunnelCard(
                    usbState = usbState,
                    onReconnect = onReconnectUsb,
                    onSetupAndroidToPc = onSetupAndroidToPc,
                    onSetupPcToAndroid = onSetupPcToAndroid,
                    onClearTunnels = onClearTunnels
                )
            } else {
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(
                        modifier = Modifier.padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        Text(
                            text = tr("ui_conexion_por_cable_usb_beaa85cf"),
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = tr("ui_este_dispositivo_no_puede_917ed94c"),
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }

            ConnectionTestModule(
                targetLabel = tr("ui_direccion_usb_3bfd938b"),
                clientState = clientState,
                onRunAutoTest = onRunAutoTest,
                onTargetChange = onTargetChange,
                onMessageChange = onMessageChange,
                onSizeSelect = onSizeSelect,
                onPing = onPing,
                onSendPacket = onSendPacket,
                onPickAndUploadFile = onPickAndUploadFile,
                onRefreshOutbox = onRefreshOutbox,
                onDownloadOutbox = onDownloadOutbox,
                showHistory = true
            )
        }
        WorkspaceTransferShortcut(onOpenTransfer, Modifier.padding(bottom = 12.dp))
    }
}

private data class UsbMapChoice(val key: String, val name: String, val deviceType: DeviceType?, val serial: String?)

@Composable
private fun UsbConnectionDiagram(
    local: String, localType: DeviceType, remote: String?, remoteType: DeviceType?,
    connected: Boolean, detected: List<com.cremacloud.core.UsbDeviceInfo>, checking: Boolean,
    testResult: com.cremacloud.ui.DockDeviceTestResult?, onTest: () -> Unit, onTestDetected: (String) -> Unit
) {
    val colors = MaterialTheme.colorScheme
    val choices = if (detected.isNotEmpty()) detected.distinctBy { it.serial }.mapIndexed { index, device ->
        UsbMapChoice("device:${device.serial}", device.description.takeIf { it.isNotBlank() } ?: tr("ui_equipo_usb_88587f35", index + 1), null, device.serial)
    } else if (connected) listOf(UsbMapChoice("verified", remote?.takeIf { it.isNotBlank() } ?: tr("ui_equipo_usb_cf3270c4"), remoteType, null))
    else emptyList()
    var selectedKey by remember { mutableStateOf<String?>(null) }
    val selected = choices.firstOrNull { it.key == selectedKey } ?: choices.firstOrNull()
    val shape = RoundedCornerShape(16.dp)
    Surface(Modifier.fillMaxWidth(), shape = shape, color = colors.surfaceContainerLow,
        border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant), contentColor = colors.onSurface) {
        Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(tr("ui_conexion_directa_cf4228f6"), style = MaterialTheme.typography.labelSmall, color = colors.primary)
            Text(tr("ui_equipos_por_cable_ce0462bd"), style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
            Text(when (choices.size) { 0 -> tr("ui_sin_equipos_detectados_c39a970a"); 1 -> tr("ui_equipo_detectado_eed51a05"); else -> tr("ui_equipos_detectados_b2ab8750", choices.size) },
                style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
            BoxWithConstraints(Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp))
                .background(colors.secondaryContainer.copy(alpha = .22f))
                .border(1.dp, colors.outlineVariant, RoundedCornerShape(12.dp))) {
                val cols = if (maxWidth >= 550.dp) 3 else 2
                val pulse = if (checking) {
                    val transition = androidx.compose.animation.core.rememberInfiniteTransition(label = tr("ui_prueba_usb_9483e6c2"))
                    transition.animateFloat(0f, 1f, androidx.compose.animation.core.infiniteRepeatable(
                        tween(700), androidx.compose.animation.core.RepeatMode.Reverse), label = tr("ui_pulso_usb_ca958aa3")).value
                } else 0f
                Canvas(Modifier.matchParentSize()) {
                    val gap = 12.dp.toPx()
                    for (x in 1..(size.width / gap).toInt()) for (y in 1..(size.height / gap).toInt()) {
                        drawCircle(colors.outline.copy(alpha = .20f), .7.dp.toPx(), Offset(x * gap, y * gap))
                    }
                }
                Column(Modifier.fillMaxWidth().padding(10.dp), horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Surface(shape = RoundedCornerShape(12.dp), color = colors.primary, contentColor = colors.onPrimary) {
                        Column(Modifier.widthIn(min = 108.dp, max = 165.dp).padding(horizontal = 12.dp, vertical = 8.dp),
                            horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(3.dp)) {
                            DeviceGlyph(localType, Modifier.size(24.dp), colors.onPrimary)
                            Text(local, style = MaterialTheme.typography.labelLarge, maxLines = 2, textAlign = androidx.compose.ui.text.style.TextAlign.Center)
                            Text(tr("ui_equipo_local_7cf2d425"), style = MaterialTheme.typography.labelSmall)
                        }
                    }
                    if (choices.isEmpty()) {
                        InteriorGlyph(InteriorIcon.USB, Modifier.padding(top = 8.dp).size(23.dp), colors.outline)
                        Text(tr("ui_conecta_un_cable_de_75b5e375"), Modifier.padding(bottom = 6.dp),
                            style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                    } else choices.chunked(cols).forEach { row ->
                        Canvas(Modifier.fillMaxWidth().height(30.dp)) {
                            row.forEachIndexed { i, node ->
                                val x = size.width * ((i + .5f) / row.size)
                                drawLine(if (node.key == selected?.key) colors.primary else colors.outline,
                                    Offset(size.width / 2, 0f), Offset(x, size.height), if (node.key == selected?.key) 2.dp.toPx() else 1.dp.toPx())
                                if (checking && node.key == selected?.key)
                                    drawCircle(colors.primary, 3.5.dp.toPx(),
                                        Offset(size.width / 2 * (1f - pulse) + x * pulse, size.height * pulse))
                            }
                        }
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(7.dp, Alignment.CenterHorizontally)) {
                            row.forEach { choice ->
                                val picked = choice.key == selected?.key
                                val tone = if (picked) colors.onSecondaryContainer else colors.onSurface
                                val cardWidth = if (row.size == 1 && cols > 1) Modifier.widthIn(max = 190.dp)
                                    else Modifier.weight(1f)
                                Surface(onClick = com.cremacloud.ui.workspaceSoundAction(WorkspaceCue.TAB) { selectedKey = choice.key }, modifier = cardWidth,
                                    shape = RoundedCornerShape(10.dp), color = if (picked) colors.secondaryContainer else colors.surface,
                                    contentColor = tone, border = androidx.compose.foundation.BorderStroke(
                                        if (picked) 2.dp else 1.dp, if (picked) colors.primary else colors.outlineVariant)) {
                                    Column(Modifier.padding(8.dp), horizontalAlignment = Alignment.CenterHorizontally,
                                        verticalArrangement = Arrangement.spacedBy(3.dp)) {
                                        if (choice.deviceType == null) InteriorGlyph(InteriorIcon.CELULAR, Modifier.size(20.dp), tone)
                                        else DeviceGlyph(choice.deviceType, Modifier.size(20.dp), tone)
                                        Text(choice.name, style = MaterialTheme.typography.labelMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
                                        Text(if (choice.serial == null) tr("ui_conexion_verificada_370748fe") else tr("ui_detectado_por_usb_78cb45db"),
                                            style = MaterialTheme.typography.labelSmall)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            Text(if (choices.isEmpty()) tr("ui_conecta_el_otro_equipo_049ae778")
                else tr("ui_selecciona_un_equipo_del_ea618ba3"),
                style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
            val measured = testResult as? com.cremacloud.ui.DockDeviceTestResult.Measured
            if (measured?.latencyMs != null && !checking) Text(
                tr("ui_enlace_medido_ms_880d80ce", measured.latencyMs), style = MaterialTheme.typography.labelMedium
            )
            Button(enabled = !checking, onClick = { selected?.serial?.let(onTestDetected) ?: onTest() },
                modifier = Modifier.align(Alignment.CenterHorizontally)) {
                Text(if (checking) tr("ui_probando_f0842ce3") else tr("ui_probar_conexion_usb_db09a8ec"))
            }
        }
    }
}


@Composable
private fun ConnectionTestModule(
    targetLabel: String,
    clientState: ClientUiState,
    onRunAutoTest: () -> Unit,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onPickAndUploadFile: () -> Unit = {},
    onRefreshOutbox: () -> Unit = {},
    onDownloadOutbox: (OutboxFileSummary) -> Unit = {},
    showHistory: Boolean = true
) {
    var mode by remember { mutableIntStateOf(0) }
    Card(
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
    ) {
        Column(
            modifier = Modifier.padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = tr("ui_pruebas_de_conexion_e90f6bd5"),
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.Bold
            )

            OutlinedTextField(
                value = clientState.targetAddress,
                onValueChange = onTargetChange,
                label = { Text(targetLabel) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )

            PrimaryTabRow(selectedTabIndex = mode) {
                Tab(selected = mode == 0, onClick = { mode = 0 }, text = { Text(tr("ui_automatica_20ec175d")) })
                if (showHistory) {
                    Tab(selected = mode == 1, onClick = { mode = 1 }, text = { Text(tr("ui_avanzada_134ca9ee")) })
                }
            }

            if (mode == 0) {
                Button(
                    onClick = onRunAutoTest,
                    enabled = !clientState.isSending,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    ActionLabel(ThemeIconKind.CHECK, if (clientState.isSending) tr("ui_probando_f0842ce3") else tr("ui_probar_conexion_9567522c"))
                }
                Text(
                    text = tr("ui_la_prueba_automatica_envia_34e3a35c"),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            } else {
                OutlinedTextField(
                    value = clientState.packetMessage,
                    onValueChange = onMessageChange,
                    label = { Text(tr("ui_mensaje_del_paquete_fc9de303")) },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth()
                )

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(tr("ui_tamano_0568cdbf"), style = MaterialTheme.typography.labelMedium)
                    listOf(64 to tr("ui_b_d1b38b47"), 4096 to tr("ui_kb_ac30cbef"), 65536 to tr("ui_kb_91ab9552")).forEach { (bytes, label) ->
                        FilterChip(
                            selected = clientState.selectedSizeBytes == bytes,
                            onClick = { onSizeSelect(bytes) },
                            label = { Text(label) }
                        )
                    }
                }

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    OutlinedButton(
                        onClick = onPing,
                        enabled = !clientState.isSending,
                        modifier = Modifier.weight(1f)
                    ) {
                        Text(if (clientState.pingPassed) tr("ui_ping_f75b61cb") else tr("ui_ping_e4be044c"))
                    }
                    Button(
                        onClick = onSendPacket,
                        enabled = !clientState.isSending,
                        modifier = Modifier.weight(1.4f)
                    ) {
                        Text(if (clientState.packetPassed) tr("ui_paquete_reenviar_95f06327") else tr("ui_enviar_paquete_41e65848"))
                    }
                }
            }

            Surface(
                color = if (clientState.isConnectionVerified) {
                    MaterialTheme.colorScheme.tertiaryContainer
                } else {
                    MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)
                },
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    val title = if (clientState.isConnectionVerified) {
                        tr("ui_conexion_exitosa_con_1a62b1e7", clientState.verifiedServerLabel ?: tr("ui_servidor_2a10462a"))
                    } else {
                        tr("ui_verificacion_local_requerida_81db2de1")
                    }
                    Text(
                        text = title,
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = FontWeight.Bold,
                        color = if (clientState.isConnectionVerified) {
                            MaterialTheme.colorScheme.onTertiaryContainer
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        }
                    )
                    Text(
                        text = tr("ui_ping_paquete_sha_7875feb7", if (clientState.pingPassed) tr("ui_ok_7ce17ef4") else tr("ui_pendiente_7d63af37"), if (clientState.packetPassed) tr("ui_ok_7ce17ef4") else tr("ui_pendiente_7d63af37")),
                        style = MaterialTheme.typography.bodySmall,
                        color = if (clientState.isConnectionVerified) {
                            MaterialTheme.colorScheme.onTertiaryContainer
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        }
                    )
                }
            }

            if (clientState.statusBanner != null) {
                Surface(
                    color = if (clientState.isErrorBanner) {
                        MaterialTheme.colorScheme.errorContainer
                    } else {
                        MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.7f)
                    },
                    shape = RoundedCornerShape(8.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = clientState.statusBanner,
                        style = MaterialTheme.typography.bodySmall,
                        color = if (clientState.isErrorBanner) {
                            MaterialTheme.colorScheme.onErrorContainer
                        } else {
                            MaterialTheme.colorScheme.onPrimaryContainer
                        },
                        modifier = Modifier.padding(10.dp)
                    )
                }
            }

            if (showHistory) {
                HorizontalDivider()

                Text(
                    text = tr("ui_historial_de_envios_d1e3c426", clientState.sentHistory.size),
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.SemiBold
                )

                if (clientState.sentHistory.isEmpty()) {
                    Text(
                        text = tr("ui_ejecuta_una_prueba_automatica_94adb847"),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else {
                    clientState.sentHistory.forEach { item ->
                        SentPacketCard(item)
                    }
                }
            }
        }
    }
}

@Composable
private fun BackButton(onBack: () -> Unit) {
    val ink = LocalContentColor.current
    val shape = RoundedCornerShape(11.dp)
    Surface(
        onClick = onBack, modifier = Modifier.padding(start = 3.dp).size(42.dp)
            .semantics { contentDescription = tr("ui_volver_84a715a7") },
        shape = shape, color = ink.copy(alpha = .10f), contentColor = ink,
        border = androidx.compose.foundation.BorderStroke(1.dp, ink.copy(alpha = .32f))
    ) {
        Box(contentAlignment = Alignment.Center) {
            InteriorGlyph(InteriorIcon.ATRAS, Modifier.size(20.dp), ink)
        }
    }
}

@Composable
private fun ShareGlyph(
    modifier: Modifier,
    tint: Color
) {
    InteriorGlyph(InteriorIcon.TRANSFERENCIAS, modifier, tint)
}

private fun Screen.notchPage(): NotchPage = when (this) {
    Screen.MODE_SELECT -> NotchPage(tr("ui_inicio_4f70d8c3"), tr("ui_elige_donde_quieres_trabajar_6d9fd058"))
    Screen.CLOUD -> NotchPage(tr("ui_nube_236ab8ed"), tr("ui_copias_de_seguridad_085c1bb6"))
    Screen.GOOGLE_DRIVE -> NotchPage(tr("ui_google_drive_07c2964c"), tr("ui_archivos_y_respaldos_211506d4"))
    Screen.LOCAL_TRANSPORT -> NotchPage(tr("ui_conexion_de_dispositivos_6a777d41"), tr("ui_conecta_tus_equipos_por_118a1ade"))
    Screen.LOCAL_USB -> NotchPage(tr("ui_conexion_usb_8bf79360"), tr("ui_vinculacion_por_cable_239c0ba9"))
    Screen.LOCAL_LAN -> NotchPage(tr("ui_conexion_lan_e08d1d99"), tr("ui_dispositivos_en_tu_red_39c5fd0b"))
    Screen.TRANSFER -> NotchPage(tr("ui_transferencias_89c62623"), tr("ui_envia_archivos_y_revisa_7bc0126d"))
    Screen.CONFIG -> NotchPage(tr("ui_ajustes_9751f876"), tr("ui_preferencias_y_almacenamiento_cc403eb2"))
    Screen.COVERS -> NotchPage(tr("ui_caratulas_b5f86887"), tr("ui_catalogo_y_descargas_c2d8cdb8"))
    Screen.SETTINGS -> NotchPage(tr("ui_apariencia_4b819e3f"), tr("ui_temas_y_estilos_dc637eb7"))
    Screen.EMULATOR -> NotchPage(tr("ui_biblioteca_497ac5c1"), tr("ui_tus_partidas_y_cuentas_ea87ee6d"))
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun TransferScreen(
    modifier: Modifier = Modifier,
    centeredEmpty: Boolean = false,
    controlledTransfers: List<ControlledTransfer> = emptyList(),
    onTransferControl: (String,TransferControlAction) -> Unit = { _, _ -> },
    clientState: ClientUiState,
    history: List<TransferredFileRecord>,
    hiddenHistory: Set<String>,
    driveConnection: DriveConnection,
    deviceName: String,
    onSendBackup: (suspend (PickedTestFile) -> Unit)?,
    serverRunning: Boolean,
    hostPeer: VerifiedPeer?,
    localDeviceType: DeviceType,
    onShareFileForClients: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onRemoveFromHistory: (String) -> Unit,
    onDeleteFile: (TransferredFileRecord) -> Unit,
    onOpenEmulator: () -> Unit,
    onOpenConnections: () -> Unit,
    onOpenLocalFiles:()->Unit, onOpenErrors:()->Unit,errorCount:Int,
    advancedMode: Boolean
) {
    val direct = clientState.canTransferFiles
    val canShare = serverRunning && hostPeer != null
    val remoteType = if (direct) clientState.remoteDeviceType else hostPeer?.peerDeviceType
    val remoteName = if (direct) clientState.verifiedServerLabel else hostPeer?.let { it.peerDeviceType.displayName(it.peerName) }
    var tab by androidx.compose.runtime.saveable.rememberSaveable { mutableIntStateOf(0) }
    var newestFirst by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(true) }
    var viewer by remember { mutableStateOf<Pair<List<WorkspaceFileEntry>,Int>?>(null) }
    var kind by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(TransferFilter.ALL) }
    var technical by remember { mutableStateOf(false) }
    var opened by remember { mutableStateOf<ReceivedBackup?>(null) }
    var accountImport by remember { mutableStateOf<com.cremacloud.core.AccountBackupSummary?>(null) }
    var delete by remember { mutableStateOf<ReceivedBackup?>(null) }
    val received = history.filter {
        it.direction == TransferDirection.RECEIVED_FROM_CLIENT || it.direction == TransferDirection.DOWNLOADED_FROM_SERVER
    }
    val backups = driveConnection.received
    var accountBackups by remember { mutableStateOf<List<com.cremacloud.core.AccountBackupSummary>>(emptyList()) }
    LaunchedEffect(backups) {
        accountBackups = com.cremacloud.core.AccountBackups.list()
    }
    val accountsByBackup = remember(accountBackups) { accountBackups.associateBy { it.backupId } }
    val backupIds = backups.mapTo(mutableSetOf()) { it.id }
    val receivedItems = (
        received.filterNot { it.id in hiddenHistory || it.sha256.lowercase() in backupIds }.map { ReceivedHistoryItem.File(it) } +
        backups.filterNot { "backup:${it.id}" in hiddenHistory }.map { ReceivedHistoryItem.Backup(it, accountsByBackup[it.id]) }
    ).let { if(newestFirst) it.sortedByDescending { row->row.timestamp } else it.sortedBy { row->row.timestamp } }
    val delivered = history.filter {
        it.id !in hiddenHistory && (it.direction == TransferDirection.SENT_TO_SERVER || it.direction == TransferDirection.STAGED_ON_SERVER)
    }.let { if(newestFirst) it.sortedByDescending { row->row.timestamp } else it.sortedBy { row->row.timestamp } }
    val dismissed = remember(clientState.targetAddress) { mutableStateListOf<String>() }
    val pending = if (direct) clientState.serverOutbox.filter { item ->
        item.id !in dismissed && received.none { it.id == item.id } &&
            controlledTransfers.none { it.download && it.sourceId == item.id }
    } else emptyList()
    val colors = MaterialTheme.colorScheme
    val canSend = direct || canShare
    val accent = remoteType?.let { deviceAccent(it) } ?: colors.primary
    val listState = rememberLazyListState()
    val tabNames = listOf(tr("ui_recibidos_79e752e3"), tr("ui_enviados_e370be5f"), tr("ui_pendientes_eaf186d9"))
    val counts = listOf(receivedItems.size, delivered.size, pending.size + controlledTransfers.size)
    val tabIcons = listOf(InteriorIcon.RECIBIDOS, InteriorIcon.ENVIADOS, InteriorIcon.TRANSFERENCIAS)
    LazyColumn(modifier, state = listState, contentPadding = PaddingValues(bottom = 14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)) {
        item(key = "transfer-actions") {
            val ink = workspaceReadableInk(colors.onSurface, colors.surface)
            Surface(color = colors.surface, contentColor = ink, shape = RoundedCornerShape(18.dp),
                border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant),
                modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(13.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(9.dp)) {
                        Box(Modifier.size(40.dp).clip(RoundedCornerShape(11.dp)).background(colors.secondaryContainer),
                            contentAlignment = Alignment.Center) {
                            DeviceGlyph(remoteType ?: localDeviceType, Modifier.size(24.dp),
                                workspaceReadableInk(accent, colors.secondaryContainer))
                        }
                        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            Text(remoteName ?: if (serverRunning) tr("ui_esperando_otro_equipo_c4face37") else tr("ui_sin_equipo_conectado_e7c2e329"),
                                style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                            Text(if (canSend) tr("ui_puedes_enviar_archivos_desde_510c1942")
                                else tr("ui_el_historial_y_los_d55af4ce"),
                                style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                        }
                        if (canSend) CollectionLabel(if (isUsbConnectionTarget(clientState.targetAddress) ||
                            (hostPeer?.peerIp?.let(::isUsbConnectionTarget) == true && !direct)) "USB" else "LAN")
                    }
                    if (canSend) FlowRow(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                        Button(
                            onClick = if (direct) onPickAndUploadFile else onShareFileForClients,
                            enabled = direct || !clientState.isTransferringFile
                        ) {
                            ShareGlyph(Modifier.size(16.dp), LocalContentColor.current)
                            Spacer(Modifier.width(7.dp))
                            Text(if (direct) tr("ui_enviar_archivo_f1f2dc37") else tr("ui_compartir_archivo_d12908bd"))
                        }
                        if (direct) OutlinedButton(onClick = onRefreshOutbox, enabled = !clientState.isTransferringFile) {
                            Text(tr("ui_actualizar_c725f8bf"))
                        }
                    } else OutlinedButton(onClick = onOpenConnections) {
                        InteriorGlyph(InteriorIcon.LAN, Modifier.size(16.dp), LocalContentColor.current)
                        Text(tr("ui_abrir_conexiones_d62b4f7c"), Modifier.padding(start = 6.dp))
                    }
                    FlowRow(horizontalArrangement=Arrangement.spacedBy(8.dp)){
                        OutlinedButton(onClick=onOpenLocalFiles){
                            InteriorGlyph(InteriorIcon.ARCHIVOS,Modifier.size(18.dp),LocalContentColor.current)
                            Spacer(Modifier.width(5.dp));Text(tr("workspace_files_title"))
                        }
                        OutlinedButton(onClick=onOpenErrors){
                            InteriorGlyph(InteriorIcon.AVISOS,Modifier.size(18.dp),LocalContentColor.current)
                            Spacer(Modifier.width(5.dp));Text(tr("history_errors",errorCount))
                        }
                    }
                    if (clientState.isTransferringFile && controlledTransfers.none { it.active }) LinearProgressIndicator(
                        progress = { clientState.transferProgress }, modifier = Modifier.fillMaxWidth())
                    clientState.transferBanner?.let {
                        Text(it, style = MaterialTheme.typography.bodySmall, color = colors.primary)
                    }
                }
            }
        }
        if (direct && clientState.peerRecentActivity.isNotEmpty()) {
            item(key = "peer-recent") {
                Surface(color=colors.surface, shape=RoundedCornerShape(18.dp),
                    border=androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant),
                    modifier=Modifier.fillMaxWidth()) {
                    Column(Modifier.padding(12.dp),verticalArrangement=Arrangement.spacedBy(6.dp)) {
                        Text(tr("core_peer_recent_activity"), style=MaterialTheme.typography.titleSmall, fontWeight=FontWeight.Bold)
                        clientState.peerRecentActivity.forEach { entry ->
                            Row(Modifier.fillMaxWidth(), verticalAlignment=Alignment.CenterVertically) {
                                Text(entry.name,modifier=Modifier.weight(1f),style=MaterialTheme.typography.bodyMedium)
                                val label = when(entry.state) {
                                    "received" -> tr("core_peer_received")
                                    "delivered" -> tr("core_peer_delivered")
                                    else -> tr("core_peer_pending", ((entry.bytes.coerceAtLeast(0) * 100 / entry.total.coerceAtLeast(1)).coerceIn(0,100)).toInt())
                                }
                                Text(label, style=MaterialTheme.typography.bodySmall, color=colors.primary)
                            }
                        }
                    }
                }
            }
        }
        item(key = "transfer-tabs") {
            CollectionTabs(tabNames.zip(tabIcons), tab.coerceIn(0,tabNames.lastIndex), counts) {
                tab = it
            }
        }

        if(tab!=2) {
                item(key = "history-filters") {
                    FlowRow(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp), itemVerticalAlignment = Alignment.CenterVertically) {
                        TransferFilter.entries.forEach { filter ->
                            FilterChip(selected = kind == filter, onClick = { kind = filter },
                                label = { Text(filter.label) },
                                leadingIcon = filter.icon?.let { icon -> {
                                    InteriorGlyph(icon, Modifier.size(16.dp), LocalContentColor.current)
                                } })
                        }
                        FilterChip(selected=newestFirst,onClick={newestFirst=!newestFirst},label={Text(tr(if(newestFirst)"history_newest" else "history_oldest"))})
                        if(tab==0) OutlinedButton(enabled = !driveConnection.busy, onClick = driveConnection::importBackup) { Text(tr("ui_importar_zip_1c5d938b")) }
                    }
                }
        }
        when(tab){
            0 -> {
                if (driveConnection.busy) {
                    item { LinearProgressIndicator(Modifier.fillMaxWidth()) }
                }
                if (driveConnection.message.isNotBlank()) {
                    item {
                        Text(
                            driveConnection.message,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.primary
                        )
                    }
                }
                val visible = receivedItems.filter { kind == TransferFilter.ALL || it.category == kind }
                if (visible.isEmpty()) {
                    item(key = "transfer-empty") {
                        if (centeredEmpty) CenteredTransferEmpty(listState, tr("ui_sin_archivos_recibidos_4dfc0ac4"), tr("ui_los_archivos_de_esta_2563d76e"))
                        else com.cremacloud.ui.EmptyState(tr("ui_sin_archivos_recibidos_4dfc0ac4"), tr("ui_los_archivos_de_esta_2563d76e"))
                    }
                }
                items(visible, key = { it.id }) { item ->
                    when (item) {
                        is ReceivedHistoryItem.File -> TransferredFileCard(
                            item.record, showTechnical = advancedMode,
                            onRemoveFromHistory = { onRemoveFromHistory(item.id) },
                            onDeleteFile = { onDeleteFile(item.record) },
                            onOpenMedia = mediaCarousel(visible.mapNotNull { row -> (row as? ReceivedHistoryItem.File)?.record?.asWorkspaceFile() },item.record.asWorkspaceFile())?.let { carousel -> { viewer=carousel } }
                        )
                        is ReceivedHistoryItem.Backup -> {
                            val account = item.account
                            if (account != null) {
                                ReceivedAccountCard(
                                    backup = item.backup,
                                    account = account,
                                    onOpenEmulator = { accountImport=account },
                                    onHide = { onRemoveFromHistory(item.id) },
                                    onDelete = { delete = item.backup }
                                )
                            } else {
                                ReceivedBackupCard(
                                    item.backup, onOpen = { opened = item.backup },
                                    onHide = { onRemoveFromHistory(item.id) },
                                    onDelete = { delete = item.backup }
                                )
                            }
                        }
                    }
                }
            }
            1 -> {
                val visibleDelivered=delivered.filter { kind==TransferFilter.ALL||transferCategory(it.storageCategory)==kind }
                if (visibleDelivered.isEmpty()) {
                    item(key = "transfer-empty") {
                        if (centeredEmpty) CenteredTransferEmpty(listState, tr("ui_sin_archivos_enviados_cdbbac07"), tr("ui_aqui_apareceran_tus_envios_feaca6a7"))
                        else com.cremacloud.ui.EmptyState(tr("ui_sin_archivos_enviados_cdbbac07"), tr("ui_aqui_apareceran_tus_envios_feaca6a7"))
                    }
                }
                items(visibleDelivered, key = { it.id }) { record ->
                    TransferredFileCard(
                        record, showTechnical = advancedMode,
                        onRemoveFromHistory = { onRemoveFromHistory(record.id) },
                        onOpenMedia=mediaCarousel(visibleDelivered.map{it.asWorkspaceFile()},record.asWorkspaceFile())?.let{ carousel->{viewer=carousel} }
                    )
                }
            }
            else -> {
                items(controlledTransfers,key={ "controlled:${it.id}" }) { transfer ->
                    ControlledTransferCard(transfer,onTransferControl)
                }
                if (pending.isEmpty() && controlledTransfers.isEmpty()) {
                    item(key = "transfer-empty") {
                        if (centeredEmpty) CenteredTransferEmpty(listState, tr("ui_sin_archivos_pendientes_03b16bad"), tr("ui_los_archivos_que_puedas_2b42be93"))
                        else com.cremacloud.ui.EmptyState(tr("ui_sin_archivos_pendientes_03b16bad"), tr("ui_los_archivos_que_puedas_2b42be93"))
                    }
                }
                items(pending, key = { it.id }) { item ->
                    OutboxPendingRow(
                        item = item,
                        onDownload = onDownloadOutbox,
                        origin = remoteName?.let { com.cremacloud.ui.hideLanAddresses(it) },
                        onReject = { dismissed.add(item.id) }
                    )
                }
            }
        }

        if (advancedMode && clientState.sentHistory.isNotEmpty()) {
            item {
                Spacer(Modifier.height(8.dp))
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.3f),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(
                                tr("ui_diagnostico_tecnico_de_red_52056f4b"),
                                style = MaterialTheme.typography.labelMedium,
                                fontWeight = FontWeight.Bold
                            )
                            TextButton(onClick = { technical = !technical }) {
                                Text(if (technical) tr("ui_ocultar_4f58415a") else tr("ui_ver_ec9ca213", clientState.sentHistory.size))
                            }
                        }
                        if (technical) {
                            clientState.sentHistory.forEach { sentItem ->
                                SentPacketCard(sentItem)
                            }
                        }
                    }
                }
            }
        }
    }
    viewer?.let{ WorkspaceMediaViewer(it.first,it.second){viewer=null} }
    accountImport?.let { account ->
        com.cremacloud.ui.DirectAccountImportDialog(account,onClose={accountImport=null},onOpenLibrary=onOpenEmulator)
    }
    opened?.let { BackupDetails(driveConnection, it, deviceName, onSendBackup) { opened = null } }
    delete?.let { backup ->
        AlertDialog(
            onDismissRequest = { delete = null },
            title = { Text(tr("ui_eliminar_esta_copia_local_501a5813")) },
            text = { Text(backup.name) },
            confirmButton = {
                TextButton(onClick = { delete = null; driveConnection.deleteBackup(backup) }) { Text(tr("ui_eliminar_54e140f9")) }
            },
            dismissButton = { TextButton(onClick = { delete = null }) { Text(tr("ui_cancelar_c111e0ab")) } }
        )
    }
}

private sealed interface ReceivedHistoryItem {
    val id: String
    val timestamp: String
    val category: TransferFilter?

    data class File(val record: TransferredFileRecord) : ReceivedHistoryItem {
        override val id get() = record.id
        override val timestamp get() = record.timestamp
        override val category get() = transferCategory(record.storageCategory)
    }

    data class Backup(val backup: ReceivedBackup, val account: com.cremacloud.core.AccountBackupSummary?) : ReceivedHistoryItem {
        override val id get() = "backup:${backup.id}"
        override val timestamp get() = backup.receivedAt
        override val category get() = transferCategory("Saves", account != null)
    }
}

@Composable
private fun OutboxPendingRow(
    item: OutboxFileSummary,
    onDownload: (OutboxFileSummary) -> Unit,
    origin:String? = null,
    onReject: () -> Unit = {}
) {
    val colors = MaterialTheme.colorScheme
    val recoverable=item.confirmedBytes in 1 until item.sizeBytes
    Surface(color = colors.surface, shape = RoundedCornerShape(14.dp),
        border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(11.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                InteriorGlyph(InteriorIcon.RECIBIDOS, Modifier.size(25.dp),
                    workspaceReadableInk(colors.primary, colors.surface))
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Text(item.filename, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold)
                    Text(formatByteSize(item.sizeBytes), style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                }
                CollectionLabel(tr(if(recoverable)"transfer_download_interrupted" else "ui_por_aceptar_bcde01f9"))
            }
            if(recoverable) {
                origin?.let { Text("${tr("ui_origen_0285f6d3")}: $it",
                    style=MaterialTheme.typography.bodySmall,color=colors.onSurfaceVariant) }
                LinearProgressIndicator(progress={item.confirmedBytes.toFloat()/item.sizeBytes},modifier=Modifier.fillMaxWidth())
                Text(tr("transfer_download_verified_missing",formatByteSize(item.confirmedBytes),
                    formatByteSize(item.sizeBytes-item.confirmedBytes)),style=MaterialTheme.typography.bodySmall,
                    color=colors.onSurfaceVariant)
            }
            HorizontalDivider(color = colors.outlineVariant.copy(alpha = .65f))
            FlowRow(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(3.dp)) {
                Button(onClick = { onDownload(item) }) {
                    Text(tr(if(recoverable)"transfer_download_continue" else "ui_aceptar_y_descargar_838acc68"))
                }
                TextButton(onClick = onReject) { Text(tr("ui_rechazar_2b004c12"), color = colors.error) }
            }
        }
    }
}

@Composable
private fun TestShareDialog(
    clientState: ClientUiState,
    onDismiss: () -> Unit,
    onPickAndUpload: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit
) {
    val isUsbTarget = clientState.targetAddress.startsWith("127.0.0.1")
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = {
            TextButton(onClick = onDismiss) { Text(tr("ui_cerrar_4b0816bb")) }
        },
        dismissButton = {},
        title = { Text(tr("ui_enviar_y_recibir_fca86f81")) },
        text = {
            Column(
                modifier = Modifier.verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Text(
                    text = tr("ui_destino_bd2fd927"),
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.Bold
                )
                Surface(
                    color = if (clientState.canTransferFiles) {
                        MaterialTheme.colorScheme.tertiaryContainer
                    } else {
                        MaterialTheme.colorScheme.surfaceVariant
                    },
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(modifier = Modifier.padding(10.dp)) {
                        Text(
                            text = if (isUsbTarget) {
                                tr("ui_cable_usb_02fa2b02", clientState.targetAddress)
                            } else {
                                tr("ui_lan_7e35e4f7", clientState.targetAddress)
                            },
                            style = MaterialTheme.typography.labelLarge,
                            fontWeight = FontWeight.SemiBold
                        )
                        Text(
                            text = when {
                                clientState.canTransferFiles -> tr("ui_listo_para_enviar_recibir_e05d1cb8")
                                clientState.isConnectionVerified -> tr("ui_esperando_verificacion_mutua_63887f26")
                                else -> tr("ui_primero_pasa_la_prueba_e065856e")
                            },
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
                if (clientState.discoveredServers.isNotEmpty()) {
                    Text(
                        text = tr("ui_otras_opciones_descubiertas_lan_62725a08"),
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.SemiBold
                    )
                    clientState.discoveredServers.forEach { server ->
                        Surface(
                            color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.6f),
                            shape = RoundedCornerShape(8.dp),
                            modifier = Modifier.fillMaxWidth().workspaceClickable { onSelectDiscovered(server) }
                        ) {
                            Row(
                                modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp),
                                horizontalArrangement = Arrangement.spacedBy(8.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Box(
                                    modifier = Modifier
                                        .size(20.dp)
                                        .clip(CircleShape)
                                        .background(MaterialTheme.colorScheme.primaryContainer),
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text("⊙", style = MaterialTheme.typography.labelSmall)
                                }
                                Text(
                                    text = "${server.deviceName} · ${server.host}:${server.port}",
                                    style = MaterialTheme.typography.bodySmall
                                )
                            }
                        }
                    }
                }
                HorizontalDivider()
                ClientTestTransferSection(
                    isConnectionVerified = clientState.isConnectionVerified,
                    canTransferFiles = clientState.canTransferFiles,
                    mutualVerified = clientState.mutualVerified,
                    isTransferring = clientState.isTransferringFile,
                    transferBanner = clientState.transferBanner,
                    onPickAndUpload = onPickAndUpload
                )
            }
        }
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun UsbTunnelCard(
    usbState: UsbBridgeState,
    onReconnect: () -> Unit,
    onSetupAndroidToPc: (String) -> Unit,
    onSetupPcToAndroid: (String) -> Unit,
    onClearTunnels: (String) -> Unit
) {
    val usbReady = usbState.devices.any { it.state == "device" }
    Surface(
        color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f),
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = tr("ui_conexion_por_cable_usb_beaa85cf"),
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold
                    )
                    Text(
                        text = usbState.statusMessage,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                OutlinedButton(onClick = onReconnect, enabled = !usbState.isBusy) {
                    Text(if (usbState.isBusy) "Buscando..." else tr("ui_reconectar_usb_ec890f6c"))
                }
            }

            if (usbReady) {
                Surface(
                    color = MaterialTheme.colorScheme.tertiaryContainer,
                    shape = RoundedCornerShape(8.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = tr("ui_usb_listo_dispositivo_autorizado_b244a2b2"),
                        style = MaterialTheme.typography.bodySmall,
                        fontWeight = FontWeight.SemiBold,
                        color = MaterialTheme.colorScheme.onTertiaryContainer,
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp)
                    )
                }
            }

            usbState.devices.forEach { dev ->
                val isAuthorized = dev.state == "device"
                FlowRow(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    Text(
                        text = "${dev.description} (${dev.serial}) [${dev.state}]",
                        style = MaterialTheme.typography.labelMedium,
                        modifier = Modifier.align(Alignment.CenterVertically)
                    )
                    OutlinedButton(
                        onClick = { onSetupAndroidToPc(dev.serial) },
                        enabled = isAuthorized && !usbState.isBusy
                    ) {
                        Text(tr("ui_tunel_android_pc_efe9aa52"))
                    }
                    OutlinedButton(
                        onClick = { onSetupPcToAndroid(dev.serial) },
                        enabled = isAuthorized && !usbState.isBusy
                    ) {
                        Text(tr("ui_tunel_pc_android_c379ac26"))
                    }
                    if (usbState.activeReversePort != null || usbState.activeForwardLocalPort != null) {
                        TextButton(onClick = { onClearTunnels(dev.serial) }, enabled = !usbState.isBusy) {
                            Text(tr("ui_cerrar_tunel_0476b471"))
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ServerPanel(
    modifier: Modifier,
    serverState: LocalServerState,
    deviceName: String,
    portInput: String,
    receivedPackets: List<ReceivedTestPacket>,
    verifiedPeers: List<VerifiedPeer>,
    onDeviceNameChange: (String) -> Unit,
    onPortChange: (String) -> Unit,
    onToggleServer: () -> Unit,
    onRefreshIps: () -> Unit,
    onClearPackets: () -> Unit
) {
    Card(
        modifier = modifier,
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
    ) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = tr("ui_modo_servidor_local_8a0b67ad"),
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.Bold
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Button(
                    onClick = onToggleServer,
                    colors = if (serverState.isRunning) {
                        ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)
                    } else {
                        ButtonDefaults.buttonColors()
                    },
                    modifier = Modifier.weight(1f)
                ) {
                    ActionLabel(if (serverState.isRunning) ThemeIconKind.STOP else ThemeIconKind.PLAY,
                        if (serverState.isRunning) tr("ui_detener_servidor_db00b7d1") else tr("ui_iniciar_servidor_31babc63"))
                }
                OutlinedButton(onClick = onRefreshIps) {
                    Text(tr("ui_actualizar_ip_7237ee26"))
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                OutlinedTextField(
                    value = deviceName,
                    onValueChange = onDeviceNameChange,
                    label = { Text(tr("ui_nombre_del_dispositivo_274d50f9")) },
                    singleLine = true,
                    enabled = !serverState.isRunning,
                    modifier = Modifier.weight(1f)
                )
                OutlinedTextField(
                    value = portInput,
                    onValueChange = onPortChange,
                    label = { Text(tr("ui_puerto_095508ba")) },
                    singleLine = true,
                    enabled = !serverState.isRunning,
                    modifier = Modifier.width(104.dp)
                )
            }

            ConnectionGuideCard(TransportKind.LAN)

            Surface(
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.6f),
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(
                        text = serverState.statusMessage,
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = FontWeight.SemiBold
                    )
                    if (serverState.lastError != null) {
                        Text(
                            text = serverState.lastError,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.error
                        )
                    }
                    SelectionContainer {
                        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            if (serverState.localAddresses.isEmpty()) {
                                Text(
                                    text = tr("ui_sin_ip_lan_puedes_1aa268f5", serverState.port),
                                    style = MaterialTheme.typography.bodySmall
                                )
                            } else {
                                serverState.localAddresses.forEach { ip ->
                                    Text(
                                        text = "http://$ip:${serverState.port}",
                                        style = MaterialTheme.typography.bodyMedium,
                                        fontFamily = FontFamily.Monospace,
                                        fontWeight = FontWeight.Medium
                                    )
                                }
                            }
                        }
                    }
                }
            }

            val readyPeers = verifiedPeers.filter { it.isReady }
            if (readyPeers.isNotEmpty()) {
                Surface(
                    color = MaterialTheme.colorScheme.tertiaryContainer,
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                        Text(
                            text = tr("ui_conexion_exitosa_preparado_para_d646fd10"),
                            style = MaterialTheme.typography.labelLarge,
                            fontWeight = FontWeight.Bold,
                            color = MaterialTheme.colorScheme.onTertiaryContainer
                        )
                        readyPeers.forEach { peer ->
                            Text(
                                text = tr("ui_paso_ping_paquete_0047168b", peer.peerName, peer.peerDeviceType.labelEs, peer.peerIp),
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onTertiaryContainer
                            )
                        }
                    }
                }
            }

            HorizontalDivider()

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = tr("ui_paquetes_de_prueba_recibidos_174d94ad", receivedPackets.size),
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.SemiBold
                )
                if (receivedPackets.isNotEmpty()) {
                    TextButton(onClick = onClearPackets) {
                        Text(tr("ui_limpiar_todo_c8fa7375"))
                    }
                }
            }

            if (receivedPackets.isEmpty()) {
                Text(
                    text = tr("ui_aun_no_llegan_paquetes_4f79ec37"),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            } else {
                receivedPackets.forEach { pkt ->
                    ReceivedPacketCard(pkt)
                }
            }
        }
    }
}

@Composable
private fun ReceivedPacketCard(pkt: ReceivedTestPacket) {
    Surface(
        color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.45f),
        shape = RoundedCornerShape(10.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Text(
                    text = "${pkt.senderName} (${pkt.senderDeviceType.labelEs})",
                    style = MaterialTheme.typography.labelLarge,
                    fontWeight = FontWeight.Bold
                )
                Text(
                    text = if (pkt.sha256Valid) tr("ui_sha_ok_7b29a42e") else tr("ui_sha_error_d206ff8c"),
                    style = MaterialTheme.typography.labelSmall,
                    fontWeight = FontWeight.Bold,
                    color = if (pkt.sha256Valid) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.error
                )
            }
            Text(text = pkt.message, style = MaterialTheme.typography.bodyMedium)
            Text(
                text = tr("ui_ip_b_68626ed3", pkt.senderAddress, pkt.payloadSizeBytes, pkt.receivedAt),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}

@Composable
private fun ClientPanel(
    modifier: Modifier,
    clientState: ClientUiState,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onDiscover: () -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onRunAutoTest: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    advancedMode: Boolean = true
) {
    var manual by remember { mutableStateOf(false) }
    Card(
        modifier = modifier,
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
    ) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            LanDevices(clientState, onDiscover, onSelectDiscovered) {
                TextButton(onClick = { manual = true }) { Text(tr("ui_conectar_por_ip_f083c823")) }
            }
            ConnectionGuideCard(TransportKind.LAN)

            ConnectionTestModule(
                targetLabel = tr("ui_ip_puerto_del_servidor_1961161c"),
                clientState = clientState,
                onRunAutoTest = onRunAutoTest,
                onTargetChange = onTargetChange,
                onMessageChange = onMessageChange,
                onSizeSelect = onSizeSelect,
                onPing = onPing,
                onSendPacket = onSendPacket,
                onPickAndUploadFile = onPickAndUploadFile,
                onRefreshOutbox = onRefreshOutbox,
                onDownloadOutbox = onDownloadOutbox,
                showHistory = advancedMode
            )
        }
    }
    if (manual) ManualLanConnection(clientState.targetAddress, clientState.isSending, { manual = false }) {
        onTargetChange(it)
        onRunAutoTest()
    }
}

@Composable
private fun SentPacketCard(item: SentPacketRecord) {
    Surface(
        color = if (item.success) {
            MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f)
        } else {
            MaterialTheme.colorScheme.errorContainer.copy(alpha = 0.45f)
        },
        shape = RoundedCornerShape(10.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Text(
                    text = item.targetUrl,
                    style = MaterialTheme.typography.labelLarge,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = if (item.success) "${item.roundTripMs} ms" else tr("ui_fallo_7b57229d"),
                    style = MaterialTheme.typography.labelSmall,
                    fontWeight = FontWeight.Bold,
                    color = if (item.success) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.error
                )
            }
            Text(text = item.message, style = MaterialTheme.typography.bodyMedium)
            Text(
                text = tr("ui_b_45d54dca", item.summary, item.payloadSizeBytes, item.sha256),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}

@Composable
private fun CenteredTransferEmpty(
    list: androidx.compose.foundation.lazy.LazyListState,
    title: String,
    subtitle: String
) {
    val density = androidx.compose.ui.platform.LocalDensity.current
    var remaining by remember(list, title, density) { mutableStateOf(144.dp) }
    LaunchedEffect(list, title, density) {
        androidx.compose.runtime.snapshotFlow {
            val layout = list.layoutInfo
            val row = layout.visibleItemsInfo.firstOrNull { it.key == "transfer-empty" }
            if (list.firstVisibleItemIndex == 0 && list.firstVisibleItemScrollOffset == 0)
                row?.let { layout.viewportEndOffset - it.offset } else null
        }.collect { available ->
            if (available != null) remaining = with(density) { available.toDp().coerceAtLeast(144.dp) }
        }
    }
    Box(Modifier.fillMaxWidth().heightIn(min = remaining), contentAlignment = Alignment.Center) {
        DesktopFilesEmpty(title, subtitle)
    }
}
