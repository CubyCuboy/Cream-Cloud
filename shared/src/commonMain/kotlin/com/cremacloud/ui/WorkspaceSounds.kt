package com.cremacloud.ui

import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.WorkspaceCue
import com.cremacloud.core.WorkspaceMusicPlayback
import com.cremacloud.core.WorkspaceMusicTrack
import com.cremacloud.core.coffeeTimeTrack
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
                playWorkspaceCue(cue, workspaceGain(settings.masterVolume, settings.effectsVolume))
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
        workspaceGain(prefs.masterVolume, prefs.musicVolume)) { audioUnavailable.value = it }
}

@Composable
internal fun WorkspaceMusicLoop(track: WorkspaceMusicTrack?, gain: Float, onUnavailable: (Boolean) -> Unit) {
    val latestGain by rememberUpdatedState(gain)
    val notify by rememberUpdatedState(onUnavailable)
    var playback by remember { mutableStateOf<WorkspaceMusicPlayback?>(null) }
    DisposableEffect(track) {
        notify(false)
        val instance = track?.let { startWorkspaceMusic(it, latestGain) { notify(true) } }
        playback = instance
        onDispose { instance?.close() }
    }
    SideEffect { playback?.setVolume(gain) }
}

internal fun workspaceSelectedTrack(prefs: WorkspaceSoundPrefs): WorkspaceMusicTrack =
    prefs.track ?: coffeeTimeTrack

@Composable
internal fun WorkspaceRouteSound(route: Any, returning: Boolean) {
    WorkspaceTransitionSound(route) { _, _ -> if (returning) WorkspaceCue.BACK else WorkspaceCue.MOVE }
}

internal enum class NoticeTone(val arrival: WorkspaceCue, val label: String) {
    SUCCESS(WorkspaceCue.NOTICE_SUCCESS, "Completado"),
    ERROR(WorkspaceCue.NOTICE_ERROR, "Error"),
    INFO(WorkspaceCue.NOTICE_INFO, "Información")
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
        PreferencePanel("Sonidos del sistema", InteriorIcon.REPRODUCIR) {
            SoundVolume("Volumen general", "Afecta todo el audio de CreamCloud.", prefs.masterVolume) {
                scope.launch { setWorkspaceMasterVolume(it) }
            }
            PreferenceSwitch("Efectos de sonido", "Activa los efectos de CreamCloud.", prefs.effects) {
                scope.launch { setWorkspaceSoundEnabled(music = false, enabled = it) }
            }
            SoundVolume("Volumen de efectos", "Independiente de la música.", prefs.effectsVolume, prefs.effects) {
                scope.launch { setWorkspaceSoundVolume(music = false, level = it) }
            }
            PreferenceLink("Biblioteca de efectos", "Escucha los sonidos del notch, los avisos y Wii U.",
                InteriorIcon.REPRODUCIR) { showEffects = true }
        }
    }
    val music: @Composable () -> Unit = {
        PreferencePanel("Música de fondo", InteriorIcon.REPRODUCIR) {
            PreferenceSwitch("Activar música", "Apagada por defecto.", prefs.music) {
                scope.launch { setWorkspaceSoundEnabled(music = true, enabled = it) }
            }
            SoundVolume("Volumen de la música", "Independiente de los efectos.", prefs.musicVolume, prefs.music) {
                scope.launch { setWorkspaceSoundVolume(music = true, level = it) }
            }
            Text(workspaceSelectedTrack(prefs).name, style = MaterialTheme.typography.bodySmall)
            PreferenceLink("Biblioteca de música", "Selecciona una pista o agrega tu propia música.",
                InteriorIcon.ARCHIVOS, onOpenLibrary)
        }
    }
    if (showEffects) androidx.compose.material3.AlertDialog(
        onDismissRequest = { showEffects = false },
        title = { Text("Biblioteca de efectos") },
        text = {
            val audible = prefs.effects && prefs.masterVolume > 0 && prefs.effectsVolume > 0
            val added = WorkspaceCue.entries.filter { it.name.startsWith("NOTICE_") || it.name.startsWith("NOTCH_") || it.name.startsWith("CONTROL_") }
            androidx.compose.foundation.lazy.LazyColumn(Modifier.heightIn(max = 420.dp)) {
                if (!audible) item {
                    Text("Activa los efectos y sube su volumen para escucharlos.", Modifier.padding(bottom = 8.dp))
                }
                item { Text("Controles, notch y avisos", style = MaterialTheme.typography.titleSmall) }
                added.forEach { cue -> item(cue.name) { EffectPreviewRow(cue, prefs, audible) } }
                item { Text("Colección de Wii U", Modifier.padding(top = 10.dp), style = MaterialTheme.typography.titleSmall) }
                WorkspaceCue.entries.filterNot { it in added }.forEach { cue ->
                    item(cue.name) { EffectPreviewRow(cue, prefs, audible) }
                }
            }
        },
        confirmButton = { TextButton(onClick = { showEffects = false }) { Text("Cerrar") } }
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
            playWorkspaceCue(cue, workspaceGain(prefs.masterVolume, prefs.effectsVolume))
        }) { Text("Escuchar") }
    }
}

@Composable
internal fun WorkspaceMusicLibrarySettings() {
    val prefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val failed by audioUnavailable.collectAsState()
    val scope = rememberCoroutineScope()
    var picking by remember { mutableStateOf(false) }
    PreferencePanel("Mi biblioteca", InteriorIcon.REPRODUCIR) {
        if (failed) Text("No se pudo reproducir esa pista. Comprueba el acceso o elige otro archivo.",
            color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
        val selected = workspaceSelectedTrack(prefs)
        val tracks = listOf(coffeeTimeTrack) + prefs.library.filterNot(isBundledWorkspaceTrack)
        tracks.forEach { track ->
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically) {
                Text(track.name, Modifier.weight(1f), style = MaterialTheme.typography.bodySmall)
                if (track.location == selected.location) Text("Elegida", style = MaterialTheme.typography.labelSmall)
                else TextButton(onClick = { scope.launch { setWorkspaceMusicTrack(track) } }) { Text("Elegir") }
                if (!isBundledWorkspaceTrack(track))
                    TextButton(onClick = { scope.launch { removeWorkspaceMusicTrack(track) } }) { Text("Quitar") }
            }
        }
        OutlinedButton(enabled = !picking, onClick = {
            scope.launch {
                picking = true
                try { pickWorkspaceMusic()?.let { setWorkspaceMusicTrack(it) } }
                finally { picking = false }
            }
        }) { Text("Añadir una pista") }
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
