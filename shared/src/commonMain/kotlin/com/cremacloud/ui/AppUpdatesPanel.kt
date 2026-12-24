package com.cremacloud.ui

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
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
    LaunchedEffect(session) { session.startOnce(); session.pollAutomatically() }
    SideEffect { session.workspaceAvailable(idle) }
    DisposableEffect(session) { onDispose { session.workspaceAvailable(false) } }
    if (!home || !idle) return
    session.offer?.let { release ->
        UpdateFrame(onDismiss = { session.decide(UpdateChoice.LATER) }, footer = {
            Button(onClick = session::review) { Text(tr("p2_open_update")) }
        }) {
            SectionTag(tr("upd3_channel_label"))
            UpdateTitle(tr("p2_available"))
            VersionPair(release.label)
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
    DisposableEffect(session) { session.browsingCatalog = true; onDispose { session.browsingCatalog = false } }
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
                    VersionPair(release?.label)
                }
            }
            if (session.catalog.isNotEmpty()) CatalogCard(session)
            val main: @Composable () -> Unit = {
                UpdateCard {
                    SectionTag(tr("upd3_status"))
                    UpdateTitle(when {
                        session.checking -> tr("ui_buscando_9870b9e5")
                        release != null -> tr(installStatus(session,release))
                        session.result != null -> tr(updateStatusKey(session.result!!))
                        else -> tr("upd3_ready")
                    }, compact = true)
                    if (session.checking) LinearProgressIndicator(Modifier.fillMaxWidth())
                    if (release != null) {
                        InstallRail(session,release)
                        if (session.downloading) DownloadProgress(session, release)
                        if (session.gate == InstallGate.UNSIGNED || session.gate == InstallGate.BLOCKED)
                            Text(tr(if(session.gate==InstallGate.UNSIGNED) "upd4_unsigned" else "p2_untrusted"),color=MaterialTheme.colorScheme.error)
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

private fun installStatus(s:UpdateSession,r:UpdateRelease):String = when {
    s.openingInstaller -> "upd4_handoff"
    s.downloadFailed -> "upd4_failed"
    s.downloading -> updatePanelLayoutStep(false,true,s.received,r.bytes)
    s.gate == InstallGate.UNSIGNED -> "upd4_unsigned_status"
    s.gate == InstallGate.BLOCKED -> "upd4_blocked"
    s.gate == InstallGate.NEED_PERMISSION || s.gate == InstallGate.REQUESTED_PERMISSION -> "upd4_permission_needed"
    s.gate == InstallGate.OPENED -> "upd4_os_confirm"
    s.gate == InstallGate.WAIT_IDLE -> "upd4_deferred"
    s.path != null -> "p2_verified"
    else -> "p2_available"
}
@OptIn(ExperimentalLayoutApi::class)
@Composable private fun InstallRail(session:UpdateSession,release:UpdateRelease) {
    val stage = when {
        session.path != null -> if(session.gate==InstallGate.OPENED) 3 else 2
        session.downloading && session.received >= release.bytes -> 1
        else -> 0
    }
    FlowRow(Modifier.fillMaxWidth(), horizontalArrangement=Arrangement.spacedBy(6.dp),
        verticalArrangement=Arrangement.spacedBy(6.dp)) {
        listOf("p2_download","upd4_verify","upd4_install").forEachIndexed { i,label ->
            val current=i==stage
            val failed = session.downloadFailed && current || session.gate == InstallGate.BLOCKED && i == 2
            val color by animateColorAsState(when {
                failed -> MaterialTheme.colorScheme.errorContainer
                current || i < stage -> MaterialTheme.colorScheme.secondaryContainer
                else -> MaterialTheme.colorScheme.surface
            }, tween(if (LocalReducedMotion.current) 0 else 180))
            Surface(shape=MaterialTheme.shapes.small, color=color,
                contentColor=when {
                    failed -> MaterialTheme.colorScheme.onErrorContainer
                    current || i<stage -> MaterialTheme.colorScheme.onSecondaryContainer
                    else -> MaterialTheme.colorScheme.onSurfaceVariant
                }) {
                Text((if(failed) "× " else if(i<stage) "✓ " else "${i+1} · ")+tr(label),Modifier.padding(horizontal=8.dp,vertical=4.dp),
                    style=MaterialTheme.typography.labelMedium,fontWeight=if(current) FontWeight.Bold else FontWeight.Normal)
            }
        }
    }
}
@Composable private fun CatalogCard(session: UpdateSession) {
    val releases = session.catalog
    var chosenBuild by rememberSaveable(releases.last().build) { mutableIntStateOf(releases.last().build) }
    val index = releases.indexOfFirst { it.build == chosenBuild }.takeIf { it >= 0 } ?: releases.lastIndex
    val choice = releases[index]
    val canInstall = choice.build > (session.installed ?: Int.MAX_VALUE)
    val available = (session.result as? UpdateCheck.Available)?.release
    UpdateCard {
        SectionTag(tr("upd5_versions"))
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { chosenBuild = releases[index-1].build }, enabled = index > 0) { Text("‹") }
            Column(Modifier.weight(1f), horizontalAlignment = Alignment.CenterHorizontally) {
                Text(choice.label, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                Text(tr("upd5_position", index+1, releases.size), style = MaterialTheme.typography.labelMedium)
            }
            OutlinedButton(onClick = { chosenBuild = releases[index+1].build }, enabled = index < releases.lastIndex) { Text("›") }
        }
        NotesPreview(choice)
        if (canInstall) {
            if (available?.build != choice.build)
                Button(onClick = { session.selectVersion(choice.build) },
                    enabled = !session.checking && !session.downloading && !session.openingInstaller && session.path == null && session.result is UpdateCheck.Available) {
                    Text(tr("upd5_select"))
                }
            else Text(tr("upd5_selected"), style = MaterialTheme.typography.labelLarge)
        } else Text(tr("upd5_older"), style = MaterialTheme.typography.bodySmall)
    }
}

@Composable private fun ReleaseReview(session: UpdateSession, dismiss: () -> Unit, idle: Boolean) {
    val release = (session.result as? UpdateCheck.Available)?.release ?: return
    val blocked = session.gate == InstallGate.BLOCKED
    val unsigned = session.gate == InstallGate.UNSIGNED && session.target == UpdateTarget.WINDOWS
    var consentUnsigned by remember(release.sha256) { mutableStateOf(false) }
    val needsGrant = session.gate == InstallGate.NEED_PERMISSION || session.gate == InstallGate.REQUESTED_PERMISSION
    val working = session.downloading || session.openingInstaller || session.gate == InstallGate.WAIT_IDLE
    UpdateFrame(dismiss, footer = {
        if(working || blocked) Button(onClick=dismiss) { Text(tr("p2_close")) }
        else if(unsigned) Column(Modifier.fillMaxWidth(), verticalArrangement=Arrangement.spacedBy(8.dp)) {
            Text(tr("upd4_unsigned_footer"),color=MaterialTheme.colorScheme.error,
                style=MaterialTheme.typography.bodySmall)
            FooterActions(label=tr("upd4_unsigned_accept"),
                enabled=idle && session.foreground && !session.checking,
                action=session::confirmUnsignedInstaller,close=dismiss)
        }
        else FooterActions(
            label = tr(when {
                needsGrant -> "upd4_allow_android"
                session.path != null -> "upd4_resume_install"
                session.downloadFailed -> "upd4_retry"
                else -> "upd4_download_install"
            }), enabled = !session.checking && (session.path == null || idle),
            action = { if(session.path == null) session.downloadAndInstall(consentUnsigned) else session.continueInstall() }, close = dismiss)
    }) {
        SectionTag(tr("upd3_package_label"))
        UpdateTitle(tr("ui_disponible_61bded49", release.label))
        VersionPair(release.label)
        Text(tr("upd3_size_build", readableUpdateSize(release.bytes), release.build), style = MaterialTheme.typography.bodySmall)
        HorizontalDivider()
        InstallRail(session,release)
        Text(tr(installStatus(session,release)), style = MaterialTheme.typography.titleMedium)
        if(session.downloading) DownloadProgress(session,release)
        if(session.path == null && !session.downloading) {
            Text(tr("upd4_consent_detail"),style=MaterialTheme.typography.bodyMedium)
            if(session.target==UpdateTarget.WINDOWS) {
                Row(Modifier.fillMaxWidth().toggleable(
                    value=consentUnsigned,role=Role.Checkbox,onValueChange={consentUnsigned=it}
                ), verticalAlignment=Alignment.CenterVertically) {
                    Checkbox(checked=consentUnsigned,onCheckedChange=null)
                    Spacer(Modifier.width(8.dp))
                    Text(tr("upd4_unsigned_preconsent"),style=MaterialTheme.typography.bodySmall)
                }
            }
        }
        if(session.downloadFailed) Text(tr("p2_package_error"), color = MaterialTheme.colorScheme.error)
        if (session.path != null) {
            Text(release.file,style=MaterialTheme.typography.bodySmall)
            val detail = when {
                session.gate==InstallGate.UNSIGNED -> "upd4_unsigned"
                session.gate==InstallGate.BLOCKED -> "p2_untrusted"
                session.handoffResult==UpdateHandoff.UNAVAILABLE -> "p2_unavailable"
                needsGrant -> "upd4_permission_detail"
                session.gate==InstallGate.OPENED -> "p2_os_opened"
                !idle || session.gate==InstallGate.WAIT_IDLE -> "p2_wait_tasks"
                else -> "upd4_restart_detail"
            }
            Text(tr(detail),color=if(blocked || unsigned) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurface)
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
    val animated by animateFloatAsState(fraction, tween(if (LocalReducedMotion.current) 0 else 160))
    LinearProgressIndicator(progress = { animated }, modifier = Modifier.fillMaxWidth())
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
        SectionTag(tr("ui_disponible_61bded49",release.label))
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
