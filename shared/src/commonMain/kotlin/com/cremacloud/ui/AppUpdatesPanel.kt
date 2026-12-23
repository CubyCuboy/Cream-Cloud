package com.cremacloud.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.cremacloud.core.GoogleDrive
import com.cremacloud.core.tr
import com.cremacloud.updates.*
import kotlin.math.max

// Use available content width, not the platform label. Large text reflows back to one column.
internal fun wideUpdater(widthDp: Float, fontScale: Float): Boolean =
    widthDp / max(1f, fontScale) >= 760f

internal fun updatePanelLayoutStep(verified: Boolean, downloading: Boolean, received: Long, size: Long): String =
    when {
        verified -> "p2_verified"
        downloading && size > 0 && received >= size -> "upd3_verifying"
        downloading -> "p2_download"
        else -> "p2_review"
    }

@Composable
internal fun StartupUpdateHost(home: Boolean, idle: Boolean) {
    val session = LocalUpdateSession.current
    LaunchedEffect(session) { session.startOnce() }
    SideEffect { session.idleForInstaller = idle }
    if (!home || !idle) return
    session.offer?.let { release ->
        UpdateFrame(onDismiss = { session.decide(UpdateChoice.LATER) }, footer = {
            Button(onClick = session::review) { Text(tr("p2_open_update")) }
        }) {
            SectionTag(tr("upd3_channel_label"))
            UpdateTitle(tr("p2_available"))
            VersionPair(release.version)
            NotesPreview(release)
            HorizontalDivider()
            TextButton(onClick = { session.decide(UpdateChoice.LATER) }) { Text(tr("p2_later")) }
            TextButton(onClick = { session.decide(UpdateChoice.SKIP) }) { Text(tr("p2_skip")) }
            TextButton(onClick = { session.decide(UpdateChoice.DISABLE) }) { Text(tr("p2_disable")) }
        }
    }
    if (session.reviewing) ReleaseReview(session, session::close, idle)
}

@Composable
internal fun AppUpdatesPanel(mobile: Boolean, onBack: () -> Unit) {
    val session = LocalUpdateSession.current
    val prefs by session.settings.collectAsState(null)
    val uri = LocalUriHandler.current
    var diagnostics by rememberSaveable { mutableStateOf(false) }
    var review by rememberSaveable { mutableStateOf(false) }
    val release = (session.result as? UpdateCheck.Available)?.release
    val platform = if (mobile) "Android" else "Windows"
    if (review && release != null) ReleaseReview(session, { review = false }, session.idleForInstaller)
    BoxWithConstraints(Modifier.fillMaxSize(), contentAlignment = Alignment.TopCenter) {
        val wide = wideUpdater(maxWidth.value, LocalDensity.current.fontScale)
        val roomy = maxWidth >= 460.dp
        Column(Modifier.widthIn(max = 1100.dp).fillMaxSize().verticalScroll(rememberScrollState())
            .padding(horizontal = if(roomy) 16.dp else 8.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)) {
            // Keep Back and the platform off the title line, including on narrow phones.
            TextButton(onClick = onBack) {
                InteriorGlyph(InteriorIcon.ATRAS, Modifier.size(18.dp))
                Spacer(Modifier.width(8.dp))
                Text(tr("ui_ajustes_9751f876"))
            }
            Surface(Modifier.fillMaxWidth(), shape = MaterialTheme.shapes.extraLarge,
                color = MaterialTheme.colorScheme.primaryContainer, contentColor = MaterialTheme.colorScheme.onPrimaryContainer) {
                Column(Modifier.fillMaxWidth().padding(if (roomy) 24.dp else 16.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    SectionTag(tr("p2_channel", platform))
                    UpdateTitle(tr("ui_actualizaciones_e48d6440"))
                    VersionPair(release?.version)
                }
            }
            val main: @Composable () -> Unit = {
                UpdateCard {
                    SectionTag(tr("upd3_status"))
                    UpdateTitle(when {
                        session.checking -> tr("ui_buscando_9870b9e5")
                        release != null -> tr(updatePanelLayoutStep(session.path != null, session.downloading, session.received, release.bytes)
                            .let { if (it == "p2_review") "p2_available" else it })
                        session.result != null -> tr(updateStatusKey(session.result!!))
                        else -> tr("upd3_ready")
                    }, compact = true)
                    if (session.checking) LinearProgressIndicator(Modifier.fillMaxWidth())
                    if (release != null) {
                        if (session.downloading) DownloadProgress(session, release)
                        NotesPreview(release)
                        Button(onClick = { review = true }) { Text(tr("p2_open_update")) }
                    } else if(!session.checking) Text(tr("upd3_check_explain"), style = MaterialTheme.typography.bodyMedium)
                    OutlinedButton(enabled = !session.checking && !session.downloading && !session.openingInstaller,
                        onClick = session::manual) { Text(tr("ui_buscar_actualizaciones_d143e965")) }
                }
            }
            val settings: @Composable () -> Unit = {
                UpdateCard {
                    SectionTag(tr("upd3_preferences"))
                    prefs?.let { state ->
                        Row(Modifier.fillMaxWidth().toggleable(state.policy.automatic, role = Role.Switch,
                            onValueChange = session::automatic).padding(vertical = 6.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                            Text(tr("p2_auto"), Modifier.weight(1f), style = MaterialTheme.typography.titleSmall)
                            Switch(checked = state.policy.automatic, onCheckedChange = null)
                        }
                        if(state.checked.isNotBlank()) Text(tr("p2_checked", GoogleDrive.formatUploadTime(state.checked)),
                            style = MaterialTheme.typography.bodySmall)
                    }
                    HorizontalDivider()
                    TextButton(onClick = { diagnostics = !diagnostics }) {
                        Text(tr(if(diagnostics) "upd3_hide_details" else "p2_diagnostics"))
                    }
                    if(diagnostics) prefs?.let {
                        if(it.checked.isBlank()) Text(tr("p2_checked", tr("p2_never")))
                        if(it.status.isNotEmpty()) Text(tr(it.status))
                        if(it.installation.isNotEmpty()) Text(tr(it.installation))
                        if(it.skippedVersion.isNotEmpty()) Text(tr("p2_skipped_version", it.skippedVersion))
                        if(it.errorKey.isNotEmpty()) Text(tr("p2_last_error", tr(it.errorKey)))
                        TextButton(onClick = { uri.openUri(RELEASES_PAGE) }) { Text(tr("ui_ver_versiones_en_github_bfa4c927")) }
                    }
                }
            }
            if(wide) Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Box(Modifier.weight(1.45f)) { main() }
                Box(Modifier.weight(1f)) { settings() }
            } else { main(); settings() }
            Spacer(Modifier.height(8.dp))
        }
    }
}

@Composable private fun ReleaseReview(session: UpdateSession, dismiss: () -> Unit, idle: Boolean) {
    val release = (session.result as? UpdateCheck.Available)?.release ?: return
    val stageKey = updatePanelLayoutStep(session.path != null,session.downloading,session.received,release.bytes)
    var confirmInstall by rememberSaveable(release.build) { mutableStateOf(false) }
    if (confirmInstall) {
        UpdateFrame({ confirmInstall = false }, footer = {
            FooterActions(tr("p2_open_installer"), enabled = idle && !session.openingInstaller,
                action = { confirmInstall = false; session.handoff() }, close = { confirmInstall = false })
        }) {
            SectionTag(tr("p2_verified"))
            UpdateTitle(tr("upd3_confirm_install"))
            VersionPair(release.version)
            Text(tr("upd3_installer_detail"))
            if(!idle) Text(tr("p2_wait_tasks"))
        }
        return
    }
    UpdateFrame(dismiss, footer = {
        FooterActions(
            label = tr(if (session.path != null) "p2_open_installer" else if(session.downloadFailed) "ui_reintentar_adec7b4f" else "p2_download_confirm"),
            enabled = !session.downloading && !session.checking && !session.openingInstaller && (session.path == null || idle),
            action = { if(session.path == null) session.download() else confirmInstall = true }, close = dismiss)
    }) {
        SectionTag(tr("upd3_package_label"))
        UpdateTitle(tr("ui_disponible_61bded49", release.version))
        Text(release.file, style = MaterialTheme.typography.titleMedium)
        Text(tr("upd3_size_build", readableUpdateSize(release.bytes), release.build), style = MaterialTheme.typography.bodySmall)
        HorizontalDivider()
        SectionTag(tr("upd3_status"))
        Text(tr(stageKey), style = MaterialTheme.typography.titleMedium)
        if(session.downloading) DownloadProgress(session,release)
        if(session.path == null && !session.downloading) Text(tr("upd3_download_detail"))
        if(session.downloadFailed) Text(tr("p2_package_error"), color = MaterialTheme.colorScheme.error)
        session.path?.let {
            SelectionContainer { Text(tr("ui_archivo_guardado_no_se_3c6fa80a") + it, style = MaterialTheme.typography.bodySmall) }
            if(!idle) Text(tr("p2_wait_tasks"))
            session.handoffResult?.let { result -> Text(tr(result.key)) }
        }
        NotesPreview(release)
    }
}

internal fun readableUpdateSize(bytes: Long): String {
    if (bytes < 1024) return "${bytes.coerceAtLeast(0L)} B"
    val unit = if(bytes < 1024L*1024) 1024L else 1024L*1024
    val tenth = bytes % unit * 10 / unit
    return "${bytes / unit}" + (if(tenth != 0L) ".$tenth" else "") + (if(unit == 1024L) " KiB" else " MiB")
}

@Composable private fun DownloadProgress(session: UpdateSession, release: UpdateRelease) {
    val fraction = (session.received.toDouble() / release.bytes).toFloat().coerceIn(0f,1f)
    LinearProgressIndicator(progress = { fraction }, modifier = Modifier.fillMaxWidth())
    Text(tr("p2_progress",(fraction * 100).toInt()), style = MaterialTheme.typography.labelLarge)
}

@Composable private fun SectionTag(text: String) {
    Text(text, Modifier.fillMaxWidth(), style = MaterialTheme.typography.labelMedium,
        fontWeight = FontWeight.SemiBold)
}

@Composable private fun UpdateTitle(text: String, compact: Boolean = false) {
    Text(text, Modifier.fillMaxWidth().semantics { heading() },
        style = if(compact) MaterialTheme.typography.titleLarge else MaterialTheme.typography.headlineMedium,
        fontWeight = FontWeight.Bold)
}

@OptIn(ExperimentalLayoutApi::class)
@Composable private fun VersionPair(candidate: String?) {
    FlowRow(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)) {
        listOfNotNull(tr("ui_version_instalada_453471ec",runningAppVersion() ?: CREAM_CLOUD_VERSION),
            candidate?.let { tr("ui_disponible_61bded49", it) }).forEach {
            Surface(shape = MaterialTheme.shapes.small,color = MaterialTheme.colorScheme.surface,
                contentColor = MaterialTheme.colorScheme.onSurface,
                border = BorderStroke(1.dp,MaterialTheme.colorScheme.outlineVariant)) {
                Text(it,Modifier.padding(horizontal=10.dp,vertical=6.dp),style=MaterialTheme.typography.labelLarge)
            }
        }
    }
}

@Composable private fun NotesPreview(release: UpdateRelease) {
    if(release.notes.isBlank()) return
    var full by rememberSaveable(release.build) { mutableStateOf(false) }
    Text(release.notes, Modifier.fillMaxWidth(), maxLines = 3, overflow = TextOverflow.Ellipsis,
        style = MaterialTheme.typography.bodyMedium)
    TextButton(onClick = { full = true }) { Text(tr("upd3_read_notes")) }
    if(full) UpdateFrame({ full = false }, footer = {
        Button(onClick = { full = false }) { Text(tr("p2_close")) }
    }) {
        SectionTag(tr("ui_disponible_61bded49",release.version))
        UpdateTitle(tr("upd3_notes_title"))
        SelectionContainer { Text(release.notes, Modifier.fillMaxWidth(), style = MaterialTheme.typography.bodyLarge) }
    }
}

// The body (including long titles on small landscape screens) scrolls; the action stays in view.
@Composable private fun UpdateFrame(onDismiss: () -> Unit, footer: @Composable () -> Unit,
    body: @Composable ColumnScope.() -> Unit) {
    Dialog(onDismissRequest=onDismiss,properties=DialogProperties(usePlatformDefaultWidth=false)) {
        Box(Modifier.fillMaxSize().safeDrawingPadding().padding(12.dp),contentAlignment=Alignment.Center) {
            Surface(Modifier.widthIn(max=660.dp).fillMaxWidth().heightIn(max=660.dp), shape=MaterialTheme.shapes.extraLarge,
                color=MaterialTheme.colorScheme.surface,tonalElevation=8.dp) {
                Column {
                    Column(Modifier.weight(1f,fill=false).fillMaxWidth().verticalScroll(rememberScrollState())
                        .padding(horizontal=20.dp,vertical=16.dp),verticalArrangement=Arrangement.spacedBy(10.dp),content=body)
                    HorizontalDivider()
                    Box(Modifier.fillMaxWidth().padding(horizontal=16.dp,vertical=8.dp),contentAlignment=Alignment.CenterEnd) { footer() }
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable private fun FooterActions(label:String, enabled:Boolean, action:()->Unit, close:()->Unit) {
    FlowRow(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(8.dp,Alignment.End),
        verticalArrangement=Arrangement.spacedBy(2.dp)) {
        TextButton(onClick=close) { Text(tr("p2_close")) }
        Button(onClick=action,enabled=enabled,cue=null) { Text(label) }
    }
}

@Composable private fun UpdateCard(content:@Composable ColumnScope.()->Unit) {
    Surface(Modifier.fillMaxWidth(),shape=MaterialTheme.shapes.large,color=MaterialTheme.colorScheme.surfaceContainerLow,
        border=BorderStroke(1.dp,MaterialTheme.colorScheme.outlineVariant)) {
        Column(Modifier.fillMaxWidth().padding(16.dp),verticalArrangement=Arrangement.spacedBy(10.dp),content=content)
    }
}
