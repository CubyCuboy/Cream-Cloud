package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.workspaceEffectBanks
import com.cremacloud.core.workspaceBankTitle
import com.cremacloud.core.WorkspaceCue
import com.cremacloud.core.WorkspaceMusicPlayback
import com.cremacloud.core.WorkspaceMusicTrack
import com.cremacloud.core.systemMusicTracks
import com.cremacloud.core.isBundledWorkspaceTrack
import com.cremacloud.core.playWorkspaceCue
import com.cremacloud.core.pickWorkspaceMusic
import com.cremacloud.core.startWorkspaceMusic
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch

internal val LocalWorkspaceCue = compositionLocalOf<(WorkspaceCue) -> Unit> { {} }

@Composable
internal fun WorkspaceCueProvider(prefs: WorkspaceSoundPrefs? = null, content: @Composable () -> Unit) {
    val stored by remember { workspaceSoundPreferences }.collectAsState(initial = null)
    val latest = rememberUpdatedState(prefs ?: stored)
    val play: (WorkspaceCue) -> Unit = remember {
        { cue ->
            latest.value?.takeIf { it.effects }?.let { settings ->
                playWorkspaceCue(cue, workspaceGain(settings.masterVolume, settings.effectsVolume), settings.effectBank)
            }
        }
    }
    CompositionLocalProvider(LocalWorkspaceCue provides play, content = content)
}

@Composable
internal fun workspaceSoundAction(cue: WorkspaceCue?, action: () -> Unit): () -> Unit {
    val play = LocalWorkspaceCue.current
    return { if (cue != null) play(cue); action() }
}

private val audioUnavailable = MutableStateFlow(false)

@Composable
internal fun WorkspaceSoundPlayer() {
    val stream = remember { workspaceSoundPreferences }
    val prefs by stream.collectAsState(WorkspaceSoundPrefs())
    WorkspaceMusicLoop(workspaceSelectedTrack(prefs).takeIf { prefs.music },
        workspaceGain(prefs.masterVolume, prefs.musicVolume), prefs.musicLoop) { audioUnavailable.value = it }
}

@Composable
internal fun WorkspaceMusicLoop(track: WorkspaceMusicTrack?, gain: Float, loop: Boolean = true, onUnavailable: (Boolean) -> Unit) {
    val latestGain by rememberUpdatedState(gain)
    val notify by rememberUpdatedState(onUnavailable)
    var playback by remember { mutableStateOf<WorkspaceMusicPlayback?>(null) }
    DisposableEffect(track) {
        notify(false)
        val instance = track?.let { startWorkspaceMusic(it, latestGain) { notify(true) } }
        playback = instance
        onDispose { instance?.close() }
    }
    SideEffect { playback?.setVolume(gain); playback?.setLoop(loop) }
}

internal fun workspaceMusicTracks(prefs: WorkspaceSoundPrefs): List<WorkspaceMusicTrack> =
    systemMusicTracks.filterNot { it.location in prefs.hiddenSystemTracks } + prefs.library.filterNot(isBundledWorkspaceTrack)

internal fun workspaceSelectedTrack(prefs: WorkspaceSoundPrefs): WorkspaceMusicTrack? =
    prefs.track?.takeUnless { it.location in prefs.hiddenSystemTracks }?.let { saved ->
        systemMusicTracks.firstOrNull { it.location == saved.location } ?: saved
    } ?: workspaceMusicTracks(prefs).firstOrNull()

internal fun workspaceStepTrack(prefs: WorkspaceSoundPrefs, step: Int): WorkspaceMusicTrack? {
    val tracks = workspaceMusicTracks(prefs)
    if (tracks.isEmpty()) return null
    val i = tracks.indexOfFirst { it.location == workspaceSelectedTrack(prefs)?.location }
    return tracks[(if (i < 0) { if (step < 0) tracks.lastIndex else 0 } else (i + step + tracks.size) % tracks.size)]
}

@Composable
internal fun WorkspaceRouteSound(route: Any, returning: Boolean) {
    WorkspaceTransitionSound(route) { _, _ -> if (returning) WorkspaceCue.BACK else WorkspaceCue.MOVE }
}

internal enum class NoticeTone(val arrival: WorkspaceCue, private val labelKey: String) {
    SUCCESS(WorkspaceCue.NOTICE_SUCCESS, "ui_completado_76a3d55a"),
    ERROR(WorkspaceCue.NOTICE_ERROR, "ui_error_7f2f6a15"),
    INFO(WorkspaceCue.NOTICE_INFO, "ui_informacion_45332d6d");

    val label: String get() = tr(labelKey)
}

internal fun notchMovementCue(previouslyOpen: Boolean, open: Boolean): WorkspaceCue? = when {
    previouslyOpen == open -> null
    open -> WorkspaceCue.NOTCH_OPEN
    else -> WorkspaceCue.NOTCH_CLOSE
}

internal val noticeDepartureCue = WorkspaceCue.NOTICE_LEAVE

/** Plays only actual transitions, not the initial composition or a recomposition. */
@Composable
internal fun <T> WorkspaceTransitionSound(state: T, cue: (T, T) -> WorkspaceCue?) {
    val play = LocalWorkspaceCue.current
    var previous by remember { mutableStateOf(state) }
    LaunchedEffect(state) {
        val next = cue(previous, state)
        previous = state
        if (next != null) play(next)
    }
}

internal fun workspaceGain(master: Int, channel: Int): Float =
    (master.coerceIn(0, 100) / 100f) * (channel.coerceIn(0, 100) / 100f)

@Composable
internal fun WorkspaceSoundsSettings(wide: Boolean, onOpenLibrary: () -> Unit) {
    val prefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val scope = rememberCoroutineScope()
    var showEffects by remember { mutableStateOf(false) }
    val system: @Composable () -> Unit = {
        PreferencePanel(tr("ui_sonidos_del_sistema_be2b706a"), InteriorIcon.REPRODUCIR) {
            SoundVolume(tr("ui_volumen_general_6deb4ce2"), tr("ui_afecta_todo_el_audio_c202a14b"), prefs.masterVolume) {
                val gain=workspaceGain(it,prefs.effectsVolume)
                scope.launch { setWorkspaceMasterVolume(it) }
                if(prefs.effects&&gain>0f)playWorkspaceCue(WorkspaceCue.ACCEPT,gain,prefs.effectBank)
            }
            PreferenceSwitch(tr("ui_efectos_de_sonido_24e936fc"), tr("ui_activa_los_efectos_de_20ed98c4"), prefs.effects) {
                scope.launch { setWorkspaceSoundEnabled(music = false, enabled = it) }
            }
            SoundVolume(tr("ui_volumen_de_efectos_17b7173a"), tr("ui_independiente_de_la_musica_cff67e99"), prefs.effectsVolume, prefs.effects) {
                val gain=workspaceGain(prefs.masterVolume,it)
                scope.launch { setWorkspaceSoundVolume(music = false, level = it) }
                if(prefs.effects&&gain>0f)playWorkspaceCue(WorkspaceCue.ACCEPT,gain,prefs.effectBank)
            }
            Text(tr("sound_bank_title"), style = MaterialTheme.typography.titleSmall)
            workspaceEffectBanks.forEach { bank ->
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text(workspaceBankTitle(bank), Modifier.weight(1f))
                    TextButton(cue = null, onClick = {
                        scope.launch { setWorkspaceEffectBank(bank) }
                        if (prefs.effects) playWorkspaceCue(WorkspaceCue.ACCEPT, workspaceGain(prefs.masterVolume, prefs.effectsVolume), bank)
                    }) { Text(tr(if (prefs.effectBank == bank) "ui_elegida_5241097c" else "ui_elegir_1c4c8859")) }
                }
            }
            PreferenceLink(tr("ui_biblioteca_de_efectos_2db4c6da"), tr("ui_escucha_los_sonidos_del_71c7630d"),
                InteriorIcon.REPRODUCIR) { showEffects = true }
        }
    }
    val music: @Composable () -> Unit = {
        PreferencePanel(tr("ui_musica_de_fondo_c47b99c9"), InteriorIcon.REPRODUCIR) {
            PreferenceSwitch(tr("ui_activar_musica_c18d5340"), tr("ui_apagada_por_defecto_e7374dc5"), prefs.music) {
                scope.launch { setWorkspaceSoundEnabled(music = true, enabled = it) }
            }
            SoundVolume(tr("ui_volumen_de_la_musica_0e1e5f49"), tr("ui_independiente_de_los_efectos_eeb44e55"), prefs.musicVolume, prefs.music) {
                scope.launch { setWorkspaceSoundVolume(music = true, level = it) }
            }
            Text(workspaceSelectedTrack(prefs)?.name ?: tr("music_system_empty"), style = MaterialTheme.typography.bodySmall)
            PreferenceSwitch(tr("music_system_loop"), tr("music_system_loop_desc"), prefs.musicLoop) {
                scope.launch { setWorkspaceMusicLoop(it) }
            }
            Row {
                for (dir in listOf(-1, 1)) TextButton(enabled = workspaceMusicTracks(prefs).isNotEmpty(), onClick = {
                    workspaceStepTrack(prefs, dir)?.let { scope.launch { setWorkspaceMusicTrack(it) } }
                }) { Text(tr(if (dir < 0) "music_system_previous" else "music_system_next")) }
            }
            PreferenceLink(tr("ui_biblioteca_de_musica_4196c759"), tr("ui_selecciona_una_pista_o_eb937734"),
                InteriorIcon.ARCHIVOS, onOpenLibrary)
        }
    }
    if (showEffects) androidx.compose.material3.AlertDialog(
        onDismissRequest = { showEffects = false },
        title = { Text(tr("ui_biblioteca_de_efectos_2db4c6da")) },
        text = {
            val audible = prefs.effects && prefs.masterVolume > 0 && prefs.effectsVolume > 0
            val added = WorkspaceCue.entries.filter { it.name.startsWith("NOTICE_") || it.name.startsWith("NOTCH_") || it.name.startsWith("CONTROL_") }
            androidx.compose.foundation.lazy.LazyColumn(Modifier.heightIn(max = 420.dp)) {
                if (!audible) item {
                    Text(tr("ui_activa_los_efectos_y_15e37a29"), Modifier.padding(bottom = 8.dp))
                }
                item { Text(tr("ui_controles_notch_y_avisos_e46d2586"), style = MaterialTheme.typography.titleSmall) }
                added.forEach { cue -> item(cue.name) { EffectPreviewRow(cue, prefs, audible) } }
                item { Text(tr("ui_coleccion_de_wii_u_d2b7b408"), Modifier.padding(top = 10.dp), style = MaterialTheme.typography.titleSmall) }
                WorkspaceCue.entries.filterNot { it in added }.forEach { cue ->
                    item(cue.name) { EffectPreviewRow(cue, prefs, audible) }
                }
            }
        },
        confirmButton = { TextButton(onClick = { showEffects = false }) { Text(tr("ui_cerrar_4b0816bb")) } }
    )
    if (wide) Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Box(Modifier.weight(1f)) { system() }
        Box(Modifier.weight(1f)) { music() }
    } else { system(); music() }
}

@Composable
private fun EffectPreviewRow(cue: WorkspaceCue, prefs: WorkspaceSoundPrefs, enabled: Boolean) {
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(cue.label, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
        TextButton(enabled = enabled, cue = null, onClick = {
            playWorkspaceCue(cue, workspaceGain(prefs.masterVolume, prefs.effectsVolume), prefs.effectBank)
        }) { Text(tr("ui_escuchar_dd30c5e6")) }
    }
}

@Composable
internal fun WorkspaceMusicLibrarySettings() {
    val prefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val failed by audioUnavailable.collectAsState()
    val scope = rememberCoroutineScope()
    var picking by remember { mutableStateOf(false) }
    PreferencePanel(tr("ui_mi_biblioteca_a5813354"), InteriorIcon.REPRODUCIR) {
        if (failed) Text(tr("ui_no_se_pudo_reproducir_64005bb8"),
            color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
        val selected = workspaceSelectedTrack(prefs)
        val tracks = workspaceMusicTracks(prefs)
        if (prefs.hiddenSystemTracks.isNotEmpty()) TextButton(onClick = { scope.launch { restoreWorkspaceSystemMusic() } }) { Text(tr("music_system_restore")) }
        tracks.forEach { track ->
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Text(track.name, Modifier.weight(1f), style = MaterialTheme.typography.bodySmall)
                if (track.location == selected?.location) Text(tr("ui_elegida_5241097c"), style = MaterialTheme.typography.labelSmall)
                else TextButton(onClick = { scope.launch { setWorkspaceMusicTrack(track) } }) { Text(tr("ui_elegir_1c4c8859")) }
                TextButton(onClick = { scope.launch { removeWorkspaceMusicTrack(track) } }) { Text(tr("ui_quitar_be78bcf6")) }
            }
        }
        OutlinedButton(enabled = !picking, onClick = {
            scope.launch {
                picking = true
                try { pickWorkspaceMusic()?.let { setWorkspaceMusicTrack(it) } }
                finally { picking = false }
            }
        }) { Text(tr("ui_anadir_una_pista_9ea0538d")) }
    }
}

@Composable
private fun SoundVolume(title: String, detail: String, volume: Int, enabled: Boolean = true, commit: (Int) -> Unit) {
    var draft by remember(volume) { mutableIntStateOf(volume) }
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.bodyMedium)
            Text(detail, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        Text("$draft%", style = MaterialTheme.typography.labelMedium)
    }
    Slider(value = draft.toFloat(), enabled = enabled, valueRange = 0f..100f,
        onValueChange = { draft = it.toInt() },
        onValueChangeFinished = { if (draft != volume) commit(draft) })
}
