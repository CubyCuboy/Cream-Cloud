package com.cremacloud.ui

import com.cremacloud.core.WorkspaceCue

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.border
import kotlinx.coroutines.delay
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.BoxWithConstraints
import com.cremacloud.ThemeIcon
import com.cremacloud.ThemeIconKind
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cremacloud.core.GameTitle
import com.cremacloud.core.PlatformBackHandler

internal enum class NotchConnectionState { IDLE, WAITING, CONNECTED, LOST, CLOUD }

internal data class NotchConnection(
    val title: String,
    val detail: String,
    val state: NotchConnectionState
)

internal data class DockCoverActivity(val title: GameTitle, val progress: Float?)

internal data class DockTransferActivity(
    val name: String, val origin: String, val destination: String, val link: String, val status: String,
    val sample: com.cremacloud.core.TransferSample? = null, val key: Any = Any()
)

internal data class DockDevice(
    val address: String, val name: String, val usb: Boolean, val active: Boolean,
    val wifi: Boolean = false, val signalBars: Int? = null,
    val type: com.cremacloud.core.DeviceType? = null, val testable: Boolean = false,
    val lastTest: DockDeviceTestResult? = null, val remoteTesting: Boolean = false, val disconnected: Boolean = false, val sharedLan: Boolean = false
) {
    val transport get() = if (usb) "USB" else if (wifi) "Wi-Fi" else "LAN"
    val signalLabel get() = signalBars?.coerceIn(0, 4)?.let { "$it/4" }
}


internal fun dockDeviceCapacity(widthDp: Int, count: Int): Int {
    val full = (widthDp + 8) / 164
    return if (full >= count) count else ((widthDp - 56) / 164).coerceIn(0, count)
}

internal enum class DockIcon { SIGNAL, TRANSFER, BELL, CHEVRON }
internal enum class DockTab(val label: String, val icon: DockIcon) {
    DOWNLOADS("Descargas", DockIcon.TRANSFER),
    UPLOADS("Envíos", DockIcon.TRANSFER),
    DEVICES("Equipos", DockIcon.SIGNAL)
}

internal fun activeDockTabs(downloads: Int, uploads: Int, devices: Int): List<DockTab> = buildList {
    if (downloads > 0) add(DockTab.DOWNLOADS)
    if (uploads > 0) add(DockTab.UPLOADS)
    if (devices > 0) add(DockTab.DEVICES)
}

internal fun selectedDockTab(requested: DockTab, available: List<DockTab>): DockTab? =
    requested.takeIf { it in available } ?: available.firstOrNull()

internal data class NotchPage(val title: String, val subtitle: String)
internal enum class NotchLesson { EXPAND, COUNTERS, PIN, DEVICES, NOTICES }

@Composable
internal fun BoxScope.WorkspaceNotchHost(content: @Composable () -> Unit) {
    Box(Modifier.align(Alignment.TopCenter).widthIn(max = 720.dp).fillMaxWidth()) {
        content()
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun AppNotch(
    dockTabs: Boolean,
    preferences: NotchPreferences = NotchPreferences(),
    onDesktopHeaderHeight: ((Int) -> Unit)? = null,
    driveUpload: DriveUpload?,
    notice: String?,
    backButton: (@Composable () -> Unit)?,
    connection: NotchConnection,
    devices: List<DockDevice> = emptyList(),
    localDownload: String?,
    driveDownload: String?,
    localUploadActivity: DockTransferActivity? = null,
    localDownloadActivity: DockTransferActivity? = null,
    driveDownloadSample: com.cremacloud.core.TransferSample? = null,
    coverDownloadCount: Int,
    activeCoverTitles: List<GameTitle>,
    mobileCoverActivity: List<DockCoverActivity>? = null,
    pendingLocalFiles: Int,
    retrying: Boolean,
    onOpenConnection: () -> Unit,
    onResumeConnection: (() -> Unit)?,
    closeLan: (() -> Unit)? = null,
    closeUsb: (() -> Unit)? = null,
    incidentCount: Int,
    driveLinked: Boolean,
    onOpenIncidents: () -> Unit,
    onOpenFiles: () -> Unit,
    onOpenDrive: () -> Unit,
    onOpenCovers: () -> Unit,
    onOpenEmulator: () -> Unit,
    onOpenCover: (GameTitle) -> Unit,
    lesson: NotchLesson? = null,
    onLessonAction: (NotchLesson) -> Unit = {},
    previewDownloads: List<DockTransferActivity> = emptyList(),
    previewUploads: List<DockTransferActivity> = emptyList(),
    simulatedDeviceTests: Boolean = false,
    localDeviceType: com.cremacloud.core.DeviceType? = null,
    onCloseDevice: ((DockDevice) -> Unit)? = null,
    onCancelLanProbe: (() -> Unit)? = null,
    onTestDevice: suspend (DockDevice) -> DockDeviceTestResult = { DockDeviceTestResult.Unavailable }
) {
    val scheme = MaterialTheme.colorScheme
    val deviceTests = rememberDockDeviceTests(devices, simulatedDeviceTests, onTestDevice)
    fun focus(option: NotchLesson): Modifier =
        if (lesson == option) Modifier.border(2.dp, scheme.primary, RoundedCornerShape(12.dp)) else Modifier
    if (!preferences.visible) {
        Row(Modifier.fillMaxWidth().then(
            if (onDesktopHeaderHeight != null) Modifier.onSizeChanged { onDesktopHeaderHeight(it.height) }
            else Modifier
        ), verticalAlignment = Alignment.CenterVertically) {
            backButton?.invoke()
            Box(Modifier.weight(1f))
            NoticeHeaderButton(incidentCount, scheme.onSurface, preferences.bellGlow, onOpenIncidents)
        }
        return
    }
    val (statusBackground, statusForeground) = when (connection.state) {
        NotchConnectionState.CONNECTED -> scheme.tertiaryContainer to scheme.onTertiaryContainer
        NotchConnectionState.LOST -> scheme.errorContainer to scheme.onErrorContainer
        NotchConnectionState.WAITING -> scheme.secondaryContainer to scheme.onSecondaryContainer
        NotchConnectionState.CLOUD -> scheme.primaryContainer to scheme.onPrimaryContainer
        NotchConnectionState.IDLE -> scheme.primaryContainer to scheme.onPrimaryContainer
    }
    val background = if (dockTabs) androidx.compose.ui.graphics.lerp(Color(0xFF072B39), scheme.primary, .13f) else statusBackground
    val container by animateColorAsState(background, tween(250), label = "notchContainer")
    val ink = if (dockTabs) notchReadableInk(container) else statusForeground
    val shape = RoundedCornerShape(bottomStart = 22.dp, bottomEnd = 22.dp)
    val fileDownloadCount = listOfNotNull(localDownload, driveDownload).size + previewDownloads.size
    val upload = driveUpload
    val localUpload = localUploadActivity
    val rotating = buildList {
        previewDownloads.forEach { add("Descarga" to it.name) }
        previewUploads.forEach { add("Envío" to it.name) }
        upload?.let { add("Envío" to it.name) }
        localUpload?.let { add("Envío local" to it.name) }
        localDownload?.let { add("Recepción LAN" to it) }
        driveDownload?.let { add("Descarga de Drive" to it) }
        mobileCoverActivity.orEmpty().forEach { add("Carátulas" to it.title.name) }
    }.distinct()
    var rotationIndex by remember(rotating) { mutableStateOf(0) }
    var pinnedActivity by remember { mutableStateOf<Pair<String, String>?>(null) }
    val pinned = pinnedActivity?.takeIf { it in rotating }
    val activityVisible = preferences.shows(NotchIndicator.ACTIVITY)
    val current = (pinned ?: rotating.getOrNull(rotationIndex)).takeIf { activityVisible }
    androidx.compose.runtime.LaunchedEffect(rotating, pinned, activityVisible) {
        if (activityVisible && pinned == null && rotating.size > 1) {
            while (true) {
                delay(3500)
                rotationIndex = (rotationIndex + 1) % rotating.size
            }
        }
    }
    val currentProgress = when (current?.first) {
        "Descarga" -> previewDownloads.firstOrNull { it.name == current.second }?.sample?.fraction
        "Envío" -> previewUploads.firstOrNull { it.name == current.second }?.sample?.fraction ?: upload?.sample?.fraction
        "Envío local" -> localUpload?.sample?.fraction
        "Recepción LAN" -> localDownloadActivity?.sample?.fraction
        "Descarga de Drive" -> driveDownloadSample?.fraction
        "Carátulas" -> mobileCoverActivity.orEmpty().firstOrNull { it.title.name == current.second }?.progress
        else -> null
    }
    val total = (mobileCoverActivity?.size ?: coverDownloadCount) + fileDownloadCount + previewUploads.size + (if (upload != null) 1 else 0) + if (localUpload != null) 1 else 0
    val uploadsShown = if (preferences.shows(NotchIndicator.UPLOAD)) listOfNotNull(upload, localUpload).size + previewUploads.size else 0
    val downloadsShown = if (preferences.shows(NotchIndicator.DOWNLOAD))
        fileDownloadCount + (mobileCoverActivity?.size ?: coverDownloadCount) else 0
    val visibleDevices = remember(devices, preferences.hidden) {
        devices.filter { preferences.shows(if (it.usb) NotchIndicator.USB else NotchIndicator.LAN) }
    }
    val connectedDevices = visibleDevices.filterNot { it.disconnected }
    val deviceLine = remember(connectedDevices, preferences.individualDevices) {
        connectedDevices.groupBy { it.usb }.entries.joinToString(" · ") { (usb, group) ->
            val transport = if (usb) "USB" else "LAN"
            val data = if (preferences.individualDevices || group.size == 1) group.joinToString(", ") { it.name }
                else group.size.toString()
            "$transport $data"
        }
    }
    var stage by remember { mutableStateOf(NotchStage.CLOSED) }
    var requestedTab by remember { mutableStateOf(DockTab.DOWNLOADS) }
    val availableTabs = activeDockTabs(downloadsShown, uploadsShown, visibleDevices.size)
    val activeTab = selectedDockTab(requestedTab, availableTabs)
    // Legacy callers render all sections without relying on tabs.
    val tab = activeTab ?: DockTab.DOWNLOADS
    val detailAvailable = activeTab != null
    androidx.compose.runtime.LaunchedEffect(activeTab) {
        if (activeTab != null && requestedTab != activeTab) requestedTab = activeTab
    }
    val liveDetails by androidx.compose.runtime.rememberUpdatedState(detailAvailable)
    val expanded = stage != NotchStage.CLOSED
    WorkspaceTransitionSound(expanded, ::notchMovementCue)
    val detailMode = stage == NotchStage.DETAILS && detailAvailable
    WorkspaceTransitionSound(stage) { previous, next ->
        when {
            previous == NotchStage.OPEN && next == NotchStage.DETAILS -> WorkspaceCue.OPEN
            previous == NotchStage.DETAILS && next == NotchStage.OPEN -> WorkspaceCue.BACK
            else -> null
        }
    }
    var travel by remember { mutableStateOf(0f) }
    val lessonAction by androidx.compose.runtime.rememberUpdatedState(onLessonAction)
    val swipe = if (preferences.expandable) Modifier.pointerInput(Unit) {
        detectVerticalDragGestures(
            onDragStart = { travel = 0f },
            onDragCancel = { travel = 0f },
            onDragEnd = {
                val next = notchSwipeTarget(stage, travel / density, liveDetails)
                if (next != stage) { stage = next; lessonAction(NotchLesson.EXPAND) }
                travel = 0f
            }
        ) { change, amount -> change.consume(); travel += amount }
    } else Modifier
    androidx.compose.runtime.LaunchedEffect(detailAvailable) {
        if (!detailAvailable && stage == NotchStage.DETAILS) stage = NotchStage.OPEN
    }
    androidx.compose.runtime.LaunchedEffect(preferences.expandable) {
        if (!preferences.expandable) stage = NotchStage.CLOSED
    }
    if (dockTabs) PlatformBackHandler(enabled = expanded && preferences.expandable) { stage = NotchStage.CLOSED }

    GlassSurface(
        modifier = Modifier.fillMaxWidth().shadow(7.dp, shape, clip = false),
        shape = shape,
        containerColor = container,
        borderColor = scheme.outlineVariant,
        effectTint = scheme.primary
    ) {
        CompositionLocalProvider(LocalContentColor provides ink) {
            Column {
                BoxWithConstraints(Modifier.fillMaxWidth()) {
                    val compactLabels = maxWidth < 430.dp
                    fun openTab(direction: DockTab) {
                        requestedTab = direction
                        if (!expanded) stage = NotchStage.OPEN
                        onLessonAction(NotchLesson.COUNTERS)
                    }
                    val togglePin: () -> Unit = {
                        pinnedActivity = if (pinned == null) current else null
                        onLessonAction(NotchLesson.PIN)
                    }
                    Column(Modifier.fillMaxWidth().animateContentSize(tween(230), Alignment.TopCenter).then(
                        if (onDesktopHeaderHeight != null) Modifier.onSizeChanged { onDesktopHeaderHeight(it.height) }
                        else Modifier
                    ).then(swipe)) {
                        Row(
                            Modifier.fillMaxWidth().padding(start = 7.dp, end = 4.dp),
                            horizontalArrangement = Arrangement.spacedBy(3.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            backButton?.invoke()
                            if (dockTabs) {
                                BoxWithConstraints(Modifier.weight(1f)) {
                                    val lan = connectedDevices.filter { !it.usb && !it.wifi }
                                    val wifi = connectedDevices.filter { it.wifi && !it.usb }
                                    val usb = connectedDevices.filter { it.usb }
                                    val groups = listOf(lan, wifi, usb).filter { it.isNotEmpty() }
                                    val named = notchNamedGroups(maxWidth.value.toInt(), groups.map { it.size },
                                        (if (uploadsShown > 0) 1 else 0) + (if (downloadsShown > 0) 1 else 0))
                                    FlowRow(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp),
                                        verticalArrangement = Arrangement.spacedBy(3.dp)) {
                                        groups.forEachIndexed { index, group ->
                                            val device = group.first()
                                            AnimatedContent(named[index], transitionSpec = {
                                                fadeIn(tween(155)) togetherWith fadeOut(tween(105))
                                            }, label = "Tamaño de indicador") { showName ->
                                                if (showName) Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                                    group.forEach { NotchNamedDevice(it, ink) }
                                                } else NotchLinkPill(device.usb, group.size, ink, wifi = device.wifi,
                                                    compact = compactLabels, level = group.mapNotNull { dockSignalLevel(it, it.lastTest) }.minOrNull())
                                            }
                                        }
                                        if (uploadsShown > 0) Box(focus(NotchLesson.COUNTERS)) {
                                            DockCounter(DockTab.UPLOADS, uploadsShown, enabled = preferences.expandable) { openTab(DockTab.UPLOADS) }
                                        }
                                        if (downloadsShown > 0) Box(focus(NotchLesson.COUNTERS)) {
                                            DockCounter(DockTab.DOWNLOADS, downloadsShown, enabled = preferences.expandable) { openTab(DockTab.DOWNLOADS) }
                                        }
                                    }
                                }
                            } else {
                                Column(Modifier.weight(1f).heightIn(min = 48.dp).padding(vertical = 4.dp)) {
                                    Text(current?.second ?: connection.title, style = MaterialTheme.typography.labelLarge,
                                        maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    if (deviceLine.isNotBlank()) Text(deviceLine,
                                        style = MaterialTheme.typography.labelSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                }
                                if (current != null && !compactLabels) DockPinButton(pinned != null, ink, focus(NotchLesson.PIN), togglePin)
                            }
                            if (preferences.shows(NotchIndicator.NOTICES)) Box(focus(NotchLesson.NOTICES)) {
                                NoticeHeaderButton(incidentCount, ink, preferences.bellGlow) {
                                    onLessonAction(NotchLesson.NOTICES)
                                    onOpenIncidents()
                                }
                            }
                            if (preferences.expandable) IconButton(
                                cue = null,
                                modifier = focus(NotchLesson.EXPAND).size(48.dp).semantics {
                                    contentDescription = if (expanded) "Plegar actividad" else "Desplegar actividad"
                                },
                                onClick = {
                                    stage = if (expanded) NotchStage.CLOSED else NotchStage.OPEN
                                    onLessonAction(NotchLesson.EXPAND)
                                }
                            ) {
                                DockGlyph(DockIcon.CHEVRON, ink, Modifier.size(18.dp).rotate(if (expanded) 180f else 0f))
                            }
                        }
                        if (dockTabs && current != null) Box(
                            Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 2.dp),
                            contentAlignment = Alignment.Center
                        ) {
                            Row(Modifier.widthIn(max = 420.dp), horizontalArrangement = Arrangement.spacedBy(5.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Text(current.second,
                                    modifier = Modifier.weight(1f, fill = false)
                                        .then(if (pinned != null) Modifier.basicMarquee() else Modifier),
                                    style = MaterialTheme.typography.labelSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                currentProgress?.let {
                                    Text("${(it.coerceIn(0f, 1f) * 100).toInt()} %", style = MaterialTheme.typography.labelSmall,
                                        fontWeight = FontWeight.Bold, maxLines = 1, softWrap = false)
                                }
                                DockPinButton(pinned != null, ink, focus(NotchLesson.PIN), togglePin)
                            }
                        }
                        if (preferences.expandable) Box(Modifier.fillMaxWidth().height(12.dp), contentAlignment = Alignment.Center) {
                            if (visibleDevices.any { it.remoteTesting || it.address == deviceTests.active }) {
                                LinearProgressIndicator(Modifier.size(width = 48.dp, height = 3.dp).semantics {
                                    contentDescription = "Prueba de conexión en curso"
                                }, color = ink, trackColor = ink.copy(alpha = .23f))
                            } else Box(Modifier.size(width = 36.dp, height = 4.dp).background(ink.copy(alpha = .5f), CircleShape))
                        }
                    }
                }
                AnimatedVisibility(
                    visible = expanded,
                    enter = expandVertically(tween(245), expandFrom = Alignment.Top) + fadeIn(tween(190)),
                    exit = shrinkVertically(tween(205), shrinkTowards = Alignment.Top) + fadeOut(tween(150))
                ) {
                    Column(Modifier.fillMaxWidth()) {
                        if (dockTabs && availableTabs.isEmpty()) {
                            Box(Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 20.dp),
                                contentAlignment = Alignment.Center) {
                                Text("Sin actividad por ahora", color = ink,
                                    style = MaterialTheme.typography.bodyMedium)
                            }
                        }
                        if (dockTabs && availableTabs.isNotEmpty()) {
                            Text("Actividad del notch", color = ink,
                                style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.Bold,
                                modifier = Modifier.padding(start = 10.dp, top = 8.dp))
                            Row(
                                Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 6.dp).selectableGroup(),
                                horizontalArrangement = Arrangement.spacedBy(4.dp)
                            ) {
                                availableTabs.forEach { entry ->
                                    val option = if (entry == DockTab.DEVICES) NotchLesson.DEVICES else NotchLesson.COUNTERS
                                    val count = when (entry) {
                                        DockTab.DOWNLOADS -> downloadsShown
                                        DockTab.UPLOADS -> uploadsShown
                                        DockTab.DEVICES -> visibleDevices.size
                                    }
                                    DockTabButton(
                                        entry, count, tab == entry,
                                        Modifier.weight(1f).then(focus(option)),
                                        onClick = { requestedTab = entry; onLessonAction(option) }
                                    )
                                }
                            }
                        }
                        if (!dockTabs || activeTab != null) AnimatedContent(targetState = tab, modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp)),
                            transitionSpec = {
                                val sign = if (targetState.ordinal >= initialState.ordinal) 1 else -1
                                (slideInHorizontally(tween(190)) { it / 4 * sign } + fadeIn(tween(140))) togetherWith
                                    (slideOutHorizontally(tween(160)) { -it / 5 * sign } + fadeOut(tween(100)))
                            }, label = "Pestaña del notch") { shownTab ->
                        val scroll = rememberScrollState()
                        BoxWithConstraints(Modifier.fillMaxWidth()) {
                            val limit = (maxHeight - 50.dp).coerceIn(0.dp, if (detailMode) 420.dp else if (shownTab == DockTab.DEVICES) 292.dp else 240.dp)
                            Column(Modifier.fillMaxWidth().animateContentSize(tween(250), Alignment.TopCenter)
                                .heightIn(max = limit).verticalScroll(scroll)) {
                                if (!dockTabs || shownTab != DockTab.DEVICES) {
                                    if (!dockTabs) HorizontalDivider()
                                    DockTransfers(upload, localUpload, localDownload, driveDownload, localDownloadActivity, driveDownloadSample, detailMode,
                                        hasCoverDownloads = shownTab != DockTab.UPLOADS && (mobileCoverActivity?.isNotEmpty() ?: (coverDownloadCount > 0)),
                                        direction = shownTab.takeIf { dockTabs },
                                        previewDownloads = previewDownloads, previewUploads = previewUploads,
                                        onFiles = { stage = NotchStage.CLOSED; onOpenFiles() },
                                        onDrive = { stage = NotchStage.CLOSED; onOpenDrive() })
                                    if (shownTab != DockTab.UPLOADS && (mobileCoverActivity?.isNotEmpty() ?: (coverDownloadCount > 0))) DropdownMenuItem(
                                        text = { Text("Carátulas · ${mobileCoverActivity?.size ?: coverDownloadCount}", color = ink) },
                                        onClick = {
                                            stage = NotchStage.CLOSED
                                            onOpenCovers()
                                        }
                                    )
                                    val visibleCovers = mobileCoverActivity ?: activeCoverTitles.map { DockCoverActivity(it, null) }
                                    visibleCovers.takeIf { shownTab != DockTab.UPLOADS }.orEmpty().take(3).forEach { cover ->
                                        val title = cover.title
                                        DropdownMenuItem(
                                            text = {
                                                Column {
                                                Text(
                                                    title.name,
                                                    modifier = Modifier.padding(start = 12.dp),
                                                    style = MaterialTheme.typography.bodySmall, color = ink,
                                                    maxLines = 2,
                                                    overflow = TextOverflow.Ellipsis
                                                )
                                                cover.progress?.let { progress ->
                                                    LinearProgressIndicator(progress = { progress }, modifier = Modifier.fillMaxWidth())
                                                }
                                                }
                                            },
                                            onClick = {
                                                stage = NotchStage.CLOSED
                                                onOpenCover(title)
                                            }
                                        )
                                    }
                                }
                                if (!dockTabs || shownTab == DockTab.DEVICES) {
                                    if (visibleDevices.isNotEmpty()) {
                                        DockDeviceCards(visibleDevices, localDeviceType, simulatedDeviceTests, detailMode, deviceTests, onCloseDevice, onCancelLanProbe)
                                    }

                                    if (!dockTabs && visibleDevices.isNotEmpty()) {
                                        DropdownMenuItem(
                                            text = {
                                                Column {
                                                    Text(connection.title, color = ink)
                                                    if (connection.detail.isNotBlank())
                                                        Text(connection.detail, style = MaterialTheme.typography.bodySmall, color = ink)
                                                }
                                            },
                                            onClick = { stage = NotchStage.CLOSED; onOpenConnection() }
                                        )
                                        DropdownMenuItem(
                                            text = { Text(if (driveLinked) "Google Drive vinculado" else "Google Drive", color = ink) },
                                            onClick = { stage = NotchStage.CLOSED; onOpenDrive() }
                                        )
                                    }
                                    if (onResumeConnection != null) {
                                        DropdownMenuItem(
                                            text = { Text(if (retrying) "Reconectando…" else "Retomar conexión", color = ink) },
                                            enabled = !retrying,
                                            onClick = {
                                                stage = NotchStage.CLOSED
                                                onResumeConnection()
                                            }
                                        )
                                    }

                                }
                            }
                        }
                        }
                        if (expanded && (closeLan != null || closeUsb != null)) {
                            HorizontalDivider(color = ink.copy(alpha = .16f), modifier = Modifier.padding(horizontal = 12.dp))
                            FlowRow(Modifier.fillMaxWidth().padding(horizontal = 8.dp),
                                horizontalArrangement = Arrangement.spacedBy(6.dp, Alignment.CenterHorizontally)) {
                                closeLan?.let { close ->
                                    FeedbackMaterialTextButton(onClick = close,
                                        colors = androidx.compose.material3.ButtonDefaults.textButtonColors(contentColor = ink)) {
                                        Text("Cerrar todas las conexiones LAN", style = MaterialTheme.typography.labelMedium)
                                    }
                                }
                                closeUsb?.let { close ->
                                    FeedbackMaterialTextButton(onClick = close,
                                        colors = androidx.compose.material3.ButtonDefaults.textButtonColors(contentColor = ink)) {
                                        Text("Cerrar todos los túneles USB", style = MaterialTheme.typography.labelMedium)
                                    }
                                }
                            }
                        }
                        if (dockTabs && detailAvailable) {
                            FeedbackMaterialTextButton(
                                colors = androidx.compose.material3.ButtonDefaults.textButtonColors(contentColor = ink),
                                onClick = {
                                    stage = if (detailMode) NotchStage.OPEN else NotchStage.DETAILS
                                    onLessonAction(NotchLesson.EXPAND)
                                },
                                modifier = Modifier.align(Alignment.CenterHorizontally).padding(vertical = 4.dp)
                                    .drawBehind {
                                        drawRoundRect(ink.copy(alpha = .72f), cornerRadius = CornerRadius(12.dp.toPx()),
                                            style = Stroke(width = 1.dp.toPx(), pathEffect = PathEffect.dashPathEffect(floatArrayOf(2.dp.toPx(), 3.dp.toPx()))))
                                    }
                            ) {
                                InteriorGlyph(InteriorIcon.EXPANDIR, Modifier.size(14.dp).rotate(if (detailMode) 180f else 0f), ink)
                                androidx.compose.foundation.layout.Spacer(Modifier.size(5.dp))
                                Text(if (detailMode) "Ver menos detalles" else "Ver más detalles",
                                    style = MaterialTheme.typography.labelMedium)
                            }
                        }
                    }
                }
                if (!dockTabs) {
                    HorizontalDivider(color = ink.copy(alpha = 0.14f), modifier = Modifier.padding(horizontal = 12.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(horizontal = 4.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Row(
                            modifier = Modifier.weight(1f)
                                .clip(shape)
                                .combinedClickable(
                                    role = Role.Button,
                                    onClickLabel = if (connection.state == NotchConnectionState.IDLE) "Elegir conexión" else "Abrir conexión",
                                    onClick = onOpenConnection
                                )
                                .height(48.dp)
                                .padding(horizontal = 10.dp, vertical = 4.dp),
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            val signal = when (connection.state) {
                                NotchConnectionState.LOST -> scheme.error
                                NotchConnectionState.CONNECTED -> scheme.tertiary
                                else -> ink
                            }
                            Canvas(Modifier.size(9.dp)) { drawCircle(signal) }
                            AnimatedContent(connection, label = "notchConnection") { current ->
                                Column {
                                    Text(
                                        current.title,
                                        style = MaterialTheme.typography.labelLarge,
                                        fontWeight = FontWeight.SemiBold,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                    if (current.detail.isNotBlank()) {
                                        Text(
                                            current.detail,
                                            style = MaterialTheme.typography.labelSmall,
                                            maxLines = 1,
                                            overflow = TextOverflow.Ellipsis
                                        )
                                    }
                                }
                            }
                        }
    
                        if (onResumeConnection != null) {
                            IconButton(
                                onClick = onResumeConnection,
                                enabled = !retrying,
                                modifier = Modifier.semantics {
                                    contentDescription = if (retrying) "Reconectando" else "Retomar conexión"
                                }
                            ) {
                                Text("↻", style = MaterialTheme.typography.titleLarge)
                            }
                        }
                    }
                }
                AnimatedVisibility(
                    visible = total > 0 || retrying,
                    enter = expandVertically() + fadeIn(),
                    exit = shrinkVertically() + fadeOut()
                ) {
                    LinearProgressIndicator(
                        modifier = Modifier.fillMaxWidth().height(3.dp),
                        color = if (retrying) scheme.error else scheme.primary,
                        trackColor = container
                    )
                }
            }
        }
    }
}

@Composable
private fun DockTabButton(tab: DockTab, count: Int, selected: Boolean, modifier: Modifier, onClick: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    val shape = RoundedCornerShape(14.dp)
    val tone = if (selected) scheme.onPrimaryContainer else LocalContentColor.current
    Surface(
        modifier = modifier.heightIn(min = 44.dp).clip(shape)
            .selectable(selected, role = Role.Tab, onClick = workspaceSoundAction(if (selected) null else WorkspaceCue.TAB, onClick))
            .semantics { stateDescription = "$count" },
        shape = shape,
        border = BorderStroke(1.dp, if (selected) scheme.primary else tone.copy(alpha = .55f)),
        color = if (selected) scheme.primaryContainer else Color.Transparent,
        contentColor = tone
    ) {
        Box(Modifier.fillMaxWidth().heightIn(min = 44.dp), contentAlignment = Alignment.Center) {
            Text(tab.label, style = MaterialTheme.typography.labelSmall, maxLines = 1)
        }
    }
}

@Composable
private fun DockCounter(tab: DockTab, count: Int, enabled: Boolean = true, onClick: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    val alert = false
    val tone = if (alert) scheme.onErrorContainer else scheme.onSecondaryContainer
    val shape = RoundedCornerShape(12.dp)
    Surface(
        modifier = Modifier.heightIn(min = 34.dp).clip(shape)
            .workspaceClickable(enabled = enabled, role = Role.Button, onClickLabel = "Abrir ${tab.label}", onClick = onClick)
            .semantics { contentDescription = "${tab.label}: $count" },
        shape = shape,
        border = BorderStroke(1.dp, scheme.outlineVariant),
        color = if (alert) scheme.errorContainer else scheme.secondaryContainer,
        contentColor = tone
    ) {
        Row(Modifier.padding(horizontal = 6.dp, vertical = 5.dp),
            horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(if (tab == DockTab.UPLOADS) "↑" else "↓", style = MaterialTheme.typography.labelMedium)
            DockBadge(count, alert)
        }
    }
}

@Composable
private fun DockBadge(count: Int, alert: Boolean) {
    val scheme = MaterialTheme.colorScheme
    val background = when {
        count == 0 -> scheme.surfaceVariant
        alert -> scheme.error
        else -> scheme.primary
    }
    val tone = when {
        count == 0 -> scheme.onSurfaceVariant
        alert -> scheme.onError
        else -> scheme.onPrimary
    }
    Surface(shape = CircleShape, color = background, contentColor = tone) {
        Text(if (count > 99) "99+" else count.toString(),
            modifier = Modifier.padding(horizontal = 5.dp, vertical = 1.dp),
            style = MaterialTheme.typography.labelSmall, fontWeight = FontWeight.Bold)
    }
}

@Composable
private fun DockGlyph(icon: DockIcon, tint: Color, modifier: Modifier) {
    val asset = when (icon) {
        DockIcon.SIGNAL -> InteriorIcon.SERVIDOR
        DockIcon.TRANSFER -> InteriorIcon.TRANSFERENCIAS
        DockIcon.BELL -> InteriorIcon.AVISOS
        DockIcon.CHEVRON -> InteriorIcon.EXPANDIR
    }
    InteriorGlyph(asset, modifier, tint)
}

@Composable
private fun DockPinButton(pinned: Boolean, tint: Color, modifier: Modifier, onClick: () -> Unit) {
    val shape = CircleShape
    Box(
        modifier.size(width = 34.dp, height = 27.dp)
            .clip(shape)
            .background(tint.copy(alpha = if (pinned) .22f else .08f))
            .selectable(selected = pinned, role = Role.Checkbox, onClick = workspaceSoundAction(if (pinned) WorkspaceCue.UNMARK else WorkspaceCue.MARK, onClick))
            .semantics { contentDescription = if (pinned) "Soltar transferencia" else "Fijar transferencia" },
        contentAlignment = Alignment.Center
    ) {
        Canvas(Modifier.size(15.dp).rotate(if (pinned) 0f else 30f)) {
            val w = size.width
            val h = size.height
            val head = Path().apply {
                moveTo(w * .25f, h * .14f)
                lineTo(w * .75f, h * .14f)
                lineTo(w * .64f, h * .42f)
                lineTo(w * .79f, h * .59f)
                lineTo(w * .79f, h * .67f)
                lineTo(w * .21f, h * .67f)
                lineTo(w * .21f, h * .59f)
                lineTo(w * .36f, h * .42f)
                close()
            }
            val stroke = 1.35.dp.toPx()
            if (pinned) drawPath(head, tint)
            else drawPath(head, tint, style = Stroke(width = stroke, join = StrokeJoin.Round))
            drawLine(tint, Offset(w * .5f, h * .67f), Offset(w * .5f, h * .94f), stroke, cap = StrokeCap.Round)
        }
    }
}

@Composable
private fun DockTransfers(
    upload: DriveUpload?, localUpload: DockTransferActivity?, localDownload: String?, driveDownload: String?,
    localDetails: DockTransferActivity?, driveSample: com.cremacloud.core.TransferSample?, detailed: Boolean,
    hasCoverDownloads: Boolean, direction: DockTab?,
    previewDownloads: List<DockTransferActivity>, previewUploads: List<DockTransferActivity>,
    onFiles: () -> Unit, onDrive: () -> Unit
) {
    val showUploads = direction == null || direction == DockTab.UPLOADS
    val showDownloads = direction == null || direction == DockTab.DOWNLOADS
    val isActive = (showUploads && (upload != null || localUpload != null || previewUploads.isNotEmpty())) ||
        (showDownloads && (localDownload != null || driveDownload != null || previewDownloads.isNotEmpty()))
    Column(Modifier.fillMaxWidth().padding(horizontal = 10.dp, vertical = 6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        if (isActive) Text("En curso", style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold)
        if (showDownloads) previewDownloads.forEach { DockActivityRow("Descarga de ejemplo", it, detailed) {} }
        if (showUploads) previewUploads.forEach { DockActivityRow("Envío de ejemplo", it, detailed) {} }
        if (showUploads && localUpload != null) DockActivityRow("Envío local", localUpload, detailed, onFiles)
        if (showUploads && upload != null) {
            DockActivityRow("Subida a Google Drive", DockTransferActivity(
                upload.name, "Este dispositivo", "Google Drive", "Internet · Google Drive",
                if (upload.sample?.fraction == 1f) "Esperando confirmación" else "Subiendo",
                sample = upload.sample
            ), detailed, onDrive)
        }
        if (showDownloads && localDownload != null) {
            DockActivityRow("Recepción local", localDetails ?: DockTransferActivity(
                localDownload, "Equipo conectado", "Este dispositivo", "Conexión local", "Recibiendo"
            ), detailed, onFiles)
        }
        if (showDownloads && driveDownload != null) {
            DockActivityRow("Descarga de Google Drive", DockTransferActivity(
                driveDownload, "Google Drive", "Este dispositivo", "Internet · Google Drive",
                if (driveSample?.fraction == 1f) "Verificando y guardando" else "Descargando",
                sample = driveSample
            ), detailed, onDrive)
        }

    }
}

private fun dockRate(rate: Long?): String = when {
    rate == null -> "Sin medición todavía"
    rate >= 1_048_576 -> "${(rate / 104_858L) / 10.0} MiB/s"
    rate >= 1_024 -> "${(rate / 102L) / 10.0} KiB/s"
    else -> "$rate B/s"
}

@Composable
private fun DockActivityRow(label: String, activity: DockTransferActivity, detailed: Boolean, onClick: () -> Unit) {
    val fraction = activity.sample?.fraction
    val percent = fraction?.let { "${(it * 100f).toInt()} %" }
    val metadata = if (!detailed) emptyList() else listOf(
        "Origen" to activity.origin,
        "Destino" to activity.destination,
        "Conexión" to activity.link,
        "Velocidad" to dockRate(activity.sample?.bytesPerSecond),
        "Estado" to activity.status
    )
    DockTransferRow(activity.name, label, percent, onClick = onClick, metadata = metadata) {
        if (fraction == null) LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
        else LinearProgressIndicator(progress = { fraction }, modifier = Modifier.fillMaxWidth())
    }
}

@Composable
private fun DockTransferRow(
    title: String,
    detail: String,
    status: String?,
    onClick: () -> Unit,
    metadata: List<Pair<String, String>> = emptyList(),
    progress: (@Composable () -> Unit)? = null
) {
    val scheme = MaterialTheme.colorScheme
    Surface(
        onClick = onClick,
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(12.dp),
        color = scheme.surface,
        contentColor = scheme.onSurface,
        border = BorderStroke(1.dp, scheme.outlineVariant)
    ) {
        Column(
            Modifier.fillMaxWidth().padding(horizontal = 10.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                Surface(shape = CircleShape, color = scheme.secondaryContainer) {
                    Box(Modifier.size(30.dp), contentAlignment = Alignment.Center) {
                        DockGlyph(DockIcon.TRANSFER, scheme.onSecondaryContainer, Modifier.size(17.dp))
                    }
                }
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Text(title, style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.SemiBold,
                        maxLines = if (metadata.isEmpty()) 2 else Int.MAX_VALUE, overflow = TextOverflow.Ellipsis)
                    Text(detail, style = MaterialTheme.typography.bodySmall, color = scheme.onSurfaceVariant,
                        maxLines = 2, overflow = TextOverflow.Ellipsis)
                }
                if (status != null) Text(status, color = scheme.primary, style = MaterialTheme.typography.labelLarge)
            }
            progress?.invoke()
            if (metadata.isNotEmpty()) {
                Column(
                    Modifier.fillMaxWidth().background(scheme.surfaceVariant.copy(alpha = .40f), RoundedCornerShape(8.dp))
                        .padding(8.dp),
                    verticalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    metadata.forEach { (label, value) ->
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text(label, Modifier.weight(.37f), style = MaterialTheme.typography.labelSmall,
                                color = scheme.onSurfaceVariant)
                            Text(value, Modifier.weight(.63f), style = MaterialTheme.typography.labelSmall,
                                color = scheme.onSurface, fontWeight = FontWeight.Medium)
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun NoticeHeaderButton(count: Int, tint: Color, glow: Boolean, onClick: () -> Unit) {
    IconButton(
        modifier = Modifier.size(48.dp).semantics {
            contentDescription = if (count == 0) "Avisos" else "Avisos sin leer: $count"
        },
        onClick = onClick
    ) {
        val tile = RoundedCornerShape(12.dp)
        val accent = MaterialTheme.colorScheme.tertiaryContainer
        Box(Modifier.size(36.dp)
            .then(if (glow && count > 0) Modifier.shadow(5.dp, tile, ambientColor = accent, spotColor = accent) else Modifier)
            .clip(tile).background(tint.copy(alpha = if (glow && count > 0) .17f else .10f))
            .border(1.dp, tint.copy(alpha = if (glow && count > 0) .64f else .38f), tile), contentAlignment = Alignment.Center) {
            DockGlyph(DockIcon.BELL, tint, Modifier.size(19.dp))
            if (count > 0) Box(Modifier.align(Alignment.TopEnd)) {
                Surface(shape = CircleShape, color = accent,
                    contentColor = MaterialTheme.colorScheme.onTertiaryContainer) {
                    Text(if (count > 99) "99+" else count.toString(), Modifier.padding(horizontal = 3.dp),
                        style = MaterialTheme.typography.labelSmall)
                }
            }
        }
    }
}

internal fun notchDragDestination(expanded: Boolean, deltaDp: Float): Boolean = when {
    deltaDp >= 18f -> true
    deltaDp <= -18f -> false
    else -> expanded
}

internal fun notchReadableInk(background: Color): Color {
    val luminance = background.luminance()
    val onDarkScore = 1.05f / (luminance + .05f)
    val onLightScore = (luminance + .05f) / .05f
    return if (onDarkScore >= onLightScore) Color.White else Color.Black
}

@Composable
internal fun WorkspaceEmptyState(title: String, detail: String, icon: InteriorIcon, modifier: Modifier = Modifier) {
    val tone = LocalContentColor.current
    val shape = RoundedCornerShape(15.dp)
    Surface(
        modifier = modifier.fillMaxWidth(),
        shape = shape,
        color = tone.copy(alpha = .06f),
        contentColor = tone,
        border = BorderStroke(1.dp, tone.copy(alpha = .17f))
    ) {
        Column(Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 13.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Box(Modifier.size(35.dp).background(tone.copy(alpha = .11f), CircleShape), contentAlignment = Alignment.Center) {
                InteriorGlyph(icon, Modifier.size(19.dp), tone)
            }
            Text(title, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.labelLarge,
                textAlign = androidx.compose.ui.text.style.TextAlign.Center)
            Text(detail, color = tone, style = MaterialTheme.typography.bodySmall,
                textAlign = androidx.compose.ui.text.style.TextAlign.Center)
        }
    }
}


internal enum class NotchStage { CLOSED, OPEN, DETAILS }

internal fun notchSwipeTarget(stage: NotchStage, deltaDp: Float, hasDetails: Boolean): NotchStage = when {
    deltaDp >= 18f -> when (stage) {
        NotchStage.CLOSED -> NotchStage.OPEN
        NotchStage.OPEN -> if (hasDetails) NotchStage.DETAILS else NotchStage.OPEN
        NotchStage.DETAILS -> NotchStage.DETAILS
    }
    deltaDp <= -18f -> when (stage) {
        NotchStage.DETAILS -> NotchStage.OPEN
        else -> NotchStage.CLOSED
    }
    else -> stage
}

/** Allocate names within the actual space after reserving compact groups and transfer counters. */
internal fun notchNamedGroups(widthDp: Int, groups: List<Int>, counters: Int): List<Boolean> {
    var spare = (widthDp - groups.size * 48 - counters * 48).coerceAtLeast(0)
    return groups.map { size ->
        val needed = 153 * size - 48
        (size > 0 && spare >= needed).also { show -> if (show) spare -= needed }
    }
}

@Composable
private fun NotchNamedDevice(device: DockDevice, ink: Color) {
    val level = dockSignalLevel(device, device.lastTest)
    val tone = notchLinkTint(level, ink.luminance() > .5f)
    Row(Modifier.widthIn(max = 148.dp).clip(RoundedCornerShape(10.dp))
        .background(ink.copy(alpha = .13f)).padding(horizontal = 6.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
        val type = device.type
        if (type != null) DeviceGlyph(type, Modifier.size(20.dp), tone)
        else InteriorGlyph(if (device.usb) InteriorIcon.USB else InteriorIcon.LAN, Modifier.size(18.dp), tone)
        Column(Modifier.weight(1f, fill = false)) {
            Text(device.name, color = ink, maxLines = 1, overflow = TextOverflow.Ellipsis,
                style = MaterialTheme.typography.labelMedium)
            val millis = (device.lastTest as? DockDeviceTestResult.Measured)?.latencyMs
            Text(if (millis == null) device.transport else device.transport + " · " + millis + " ms",
                color = tone, maxLines = 1, style = MaterialTheme.typography.labelSmall)
        }
        if (!device.usb || level != null) DockSignalBars(level, dockQuality(level), tintOverride = tone)
    }
}

@Composable
private fun NotchLinkPill(
    usb: Boolean, count: Int, ink: Color, wifi: Boolean = false, compact: Boolean = false, level: Int? = null
) {
    val type = if (usb) "USB" else if (wifi) "Wi-Fi" else "LAN"
    val shape = RoundedCornerShape(12.dp)
    val tone = level?.let { notchLinkTint(it, lightInk = ink.luminance() > .5f) } ?: ink
    Row(Modifier.clip(shape).background(tone.copy(alpha = .16f))
        .border(1.dp, tone.copy(alpha = .32f), shape)
        .semantics { contentDescription = "$type: $count conectados" }.padding(horizontal = 6.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
        InteriorGlyph(if (usb) InteriorIcon.USB else if (wifi) InteriorIcon.SENAL else InteriorIcon.LAN, Modifier.size(13.dp), tone)
        Text(if (compact) count.toString() else "$type $count", color = tone, style = MaterialTheme.typography.labelSmall, maxLines = 1)
    }
}
