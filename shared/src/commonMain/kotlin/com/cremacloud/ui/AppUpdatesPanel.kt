package com.cremacloud.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import com.cremacloud.core.GoogleDrive
import com.cremacloud.core.tr
import com.cremacloud.updates.*

@Composable
internal fun StartupUpdateHost(home: Boolean, idle: Boolean) {
    val safeToInterrupt = home && idle
    val session = LocalUpdateSession.current
    LaunchedEffect(session) { session.startOnce() }
    // The startup prompt waits for Home, outside transfers, media and other dialogs.
    val release = session.offer
    if (safeToInterrupt && release != null) {
        Dialog(onDismissRequest = { session.decide(UpdateChoice.LATER) }) {
            Surface(shape = MaterialTheme.shapes.extraLarge, tonalElevation = 8.dp) {
                Column(Modifier.widthIn(max = 490.dp).verticalScroll(rememberScrollState()).padding(24.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text(tr("p2_available"), style = MaterialTheme.typography.titleLarge)
                    Text(tr("ui_disponible_61bded49", release.version), color = MaterialTheme.colorScheme.primary)
                    if (release.notes.isNotBlank()) Text(release.notes, style = MaterialTheme.typography.bodyMedium)
                    Button(onClick = session::review) { Text(tr("p2_open_update")) }
                    TextButton(onClick = { session.decide(UpdateChoice.LATER) }) { Text(tr("p2_later")) }
                    TextButton(onClick = { session.decide(UpdateChoice.SKIP) }) { Text(tr("p2_skip")) }
                    TextButton(onClick = { session.decide(UpdateChoice.DISABLE) }) { Text(tr("p2_disable")) }
                }
            }
        }
    }
    if (session.reviewing && safeToInterrupt) {
        Dialog(onDismissRequest = session::close) {
            Surface(shape = MaterialTheme.shapes.extraLarge, tonalElevation = 8.dp) {
                Column(Modifier.widthIn(max = 560.dp).verticalScroll(rememberScrollState()).padding(22.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    UpdateReleaseCard(session, allowHandoff = safeToInterrupt)
                    TextButton(onClick = session::close) { Text(tr("p2_close")) }
                }
            }
        }
    }
    // Leaving the updater to run a task never prompts the user mid-task.
    SideEffect { session.idleForInstaller = idle }
}

@Composable
internal fun AppUpdatesPanel(mobile: Boolean) {
    val session = LocalUpdateSession.current
    val prefs by session.settings.collectAsState(null)
    var showDiagnosis by remember { mutableStateOf(false) }
    val uri = LocalUriHandler.current
    Column(Modifier.fillMaxWidth().padding(12.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        SettingsCard(tr("ui_actualizaciones_e48d6440")) {
            Text(tr("ui_version_instalada_453471ec", runningAppVersion() ?: CREAM_CLOUD_VERSION),
                style = MaterialTheme.typography.titleLarge)
            Text(tr("p2_channel", if (mobile) "Android" else "Windows"), style = MaterialTheme.typography.labelMedium)
            prefs?.let { current ->
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text(tr("p2_auto"), Modifier.weight(1f))
                    Switch(checked = current.policy.automatic, onCheckedChange = session::automatic)
                }
            }
            Button(enabled = !session.checking && !session.downloading, onClick = session::manual) {
                Text(tr(if(session.checking) "ui_buscando_9870b9e5" else "ui_buscar_actualizaciones_d143e965"))
            }
            if (session.checking) LinearProgressIndicator(Modifier.fillMaxWidth())
            else session.result?.takeUnless { it is UpdateCheck.Available }?.let { Text(tr(updateStatusKey(it))) }
        }
        if(session.result is UpdateCheck.Available) UpdateReleaseCard(session, allowHandoff = session.idleForInstaller)
        OutlinedButton(onClick = { showDiagnosis = !showDiagnosis }) { Text(tr("p2_diagnostics")) }
        if (showDiagnosis) SettingsCard(tr("p2_diagnostics")) {
            prefs?.let {
                Text(tr("p2_checked", if (it.checked.isBlank()) tr("p2_never") else GoogleDrive.formatUploadTime(it.checked)))
                if(it.status.isNotEmpty()) Text(tr(it.status))
                if(it.installation.isNotEmpty()) Text(tr(it.installation))
                if(it.skippedVersion.isNotEmpty()) Text(tr("p2_skipped_version", it.skippedVersion))
                if(it.errorKey.isNotEmpty()) Text(tr("p2_last_error", tr(it.errorKey)))
            }
            TextButton(onClick = { uri.openUri(RELEASES_PAGE) }) { Text(tr("ui_ver_versiones_en_github_bfa4c927")) }
        }
    }
}

@Composable
private fun UpdateReleaseCard(session: UpdateSession, allowHandoff: Boolean) {
    val release = (session.result as? UpdateCheck.Available)?.release ?: return
    val percent = (session.received * 100 / release.bytes).toInt().coerceIn(0,100)
    SettingsCard(tr("ui_disponible_61bded49", release.version)) {
        val stage = when { session.path != null -> 3; session.downloading -> 2; else -> 1 }
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            listOf("p2_review","p2_download","p2_verified").forEachIndexed { index, key ->
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    LinearProgressIndicator(progress = { if (stage > index) 1f else 0f }, modifier = Modifier.fillMaxWidth())
                    Text(tr(key), style = MaterialTheme.typography.labelSmall)
                }
            }
        }
        Text(tr("ui_mb_50a1d248", release.file, release.bytes / 1048576), style = MaterialTheme.typography.bodySmall)
        if (release.notes.isNotBlank()) Text(release.notes, style = MaterialTheme.typography.bodyMedium)
        if (session.path == null) Button(enabled = !session.downloading && !session.checking, cue = null, onClick = session::download) {
            Text(tr(if(session.downloadFailed) "ui_reintentar_adec7b4f" else "p2_download_confirm"))
        }
        if (session.downloading) {
            LinearProgressIndicator(progress = { percent / 100f }, modifier = Modifier.fillMaxWidth())
            Text(tr("p2_progress", percent))
        }
        if (session.downloadFailed) Text(tr("p2_package_error"), color = MaterialTheme.colorScheme.error)
        session.path?.let {
            Text(tr("ui_archivo_guardado_no_se_3c6fa80a") + it)
            Button(enabled = allowHandoff && !session.openingInstaller, onClick = session::handoff) { Text(tr("p2_open_installer")) }
            session.handoffResult?.let { res -> Text(tr(res.key)) }
            if (!allowHandoff) Text(tr("p2_wait_tasks"))
        }
    }
}
