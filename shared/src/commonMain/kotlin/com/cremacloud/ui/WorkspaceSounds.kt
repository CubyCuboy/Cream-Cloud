package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.ui.text.font.FontWeight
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
            latest.value?.let { settings -> playConfiguredWorkspaceCue(settings,cue) }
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

/** A muted action or an inaudible channel resolves to no playback, including previews. */
internal fun effectiveWorkspaceBank(prefs:WorkspaceSoundPrefs,cue:WorkspaceCue):String? {
    val override=prefs.cueOverrides[cue]
    return if(override==WORKSPACE_EFFECT_MUTE)null else
        override?.takeIf{it in workspaceEffectBanks} ?: prefs.effectBank.takeIf{it in workspaceEffectBanks} ?: "system"
}

internal fun playConfiguredWorkspaceCue(
    prefs:WorkspaceSoundPrefs,cue:WorkspaceCue,
    player:(WorkspaceCue,Float,String)->Unit = ::playWorkspaceCue
):Boolean {
    val gain=workspaceGain(prefs.masterVolume,prefs.effectsVolume)
    val bank=effectiveWorkspaceBank(prefs,cue)
    if(!prefs.effects||gain<=0f||bank==null)return false
    player(cue,gain,bank)
    return true
}

@Composable
internal fun WorkspaceSoundsSettings(onOpenLibrary: () -> Unit, onOpenEffects:()->Unit) {
    val prefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val scope = rememberCoroutineScope()
    val system: @Composable () -> Unit = {
        PreferencePanel(tr("ui_sonidos_del_sistema_be2b706a"), InteriorIcon.REPRODUCIR) {
            SoundVolume(tr("ui_volumen_general_6deb4ce2"), tr("ui_afecta_todo_el_audio_c202a14b"), prefs.masterVolume) {
                scope.launch { setWorkspaceMasterVolume(it) }
                playConfiguredWorkspaceCue(prefs.copy(masterVolume=it),WorkspaceCue.ACCEPT)
            }
            PreferenceSwitch(tr("ui_efectos_de_sonido_24e936fc"), tr("ui_activa_los_efectos_de_20ed98c4"), prefs.effects) {
                scope.launch { setWorkspaceSoundEnabled(music = false, enabled = it) }
            }
            SoundVolume(tr("ui_volumen_de_efectos_17b7173a"), tr("ui_independiente_de_la_musica_cff67e99"), prefs.effectsVolume, prefs.effects) {
                scope.launch { setWorkspaceSoundVolume(music = false, level = it) }
                playConfiguredWorkspaceCue(prefs.copy(effectsVolume=it),WorkspaceCue.ACCEPT)
            }
            Text(tr("sound_bank_title"), style = MaterialTheme.typography.titleSmall)
            workspaceEffectBanks.forEach { bank ->
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text(workspaceBankTitle(bank), Modifier.weight(1f))
                    TextButton(cue = null, onClick = {
                        scope.launch { setWorkspaceEffectBank(bank) }
                        playConfiguredWorkspaceCue(prefs.copy(effectBank=bank),WorkspaceCue.ACCEPT)
                    }) { Text(tr(if (prefs.effectBank == bank) "ui_elegida_5241097c" else "ui_elegir_1c4c8859")) }
                }
            }
            PreferenceLink(tr("effects_configure_actions"), tr("effects_configure_actions_detail"),
                InteriorIcon.REPRODUCIR,onOpenEffects)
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
    system()
    music()
}

internal val workspaceEffectGroups=listOf(
        "effects_group_navigation" to listOf(WorkspaceCue.KEY,WorkspaceCue.MOVE,WorkspaceCue.ACCEPT,WorkspaceCue.BACK,WorkspaceCue.START,WorkspaceCue.OPEN,WorkspaceCue.TAB,WorkspaceCue.MARK,WorkspaceCue.UNMARK),
        "effects_group_operations" to listOf(WorkspaceCue.SEARCH,WorkspaceCue.RESULTS,WorkspaceCue.PROFILE,WorkspaceCue.DISCONNECT,WorkspaceCue.SUCCESS,WorkspaceCue.ERROR),
        "effects_group_notch" to listOf(WorkspaceCue.NOTCH_OPEN,WorkspaceCue.NOTCH_CLOSE,WorkspaceCue.NOTICE_INFO,WorkspaceCue.NOTICE_SUCCESS,WorkspaceCue.NOTICE_ERROR,WorkspaceCue.NOTICE_LEAVE,WorkspaceCue.NOTICE_DELETE,WorkspaceCue.NOTICE_CLEAR),
        "effects_group_controls" to listOf(WorkspaceCue.CONTROL_ON,WorkspaceCue.CONTROL_OFF)
    )

@Composable
internal fun WorkspaceEffectSettings() {
    val prefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val scope=rememberCoroutineScope()
    val audible=prefs.effects && prefs.masterVolume>0 && prefs.effectsVolume>0
    PreferencePanel(tr("effects_general"),InteriorIcon.REPRODUCIR) {
        PreferenceSwitch(tr("ui_efectos_de_sonido_24e936fc"),tr("ui_activa_los_efectos_de_20ed98c4"),prefs.effects) {
            scope.launch { setWorkspaceSoundEnabled(music=false,enabled=it) }
        }
        SoundVolume(tr("ui_volumen_de_efectos_17b7173a"),tr("ui_independiente_de_la_musica_cff67e99"),prefs.effectsVolume,prefs.effects) {
            scope.launch { setWorkspaceSoundVolume(music=false,level=it) }
            playConfiguredWorkspaceCue(prefs.copy(effectsVolume=it),WorkspaceCue.ACCEPT)
        }
        Text(tr("effects_current_bank",workspaceBankTitle(prefs.effectBank)),style=MaterialTheme.typography.bodyMedium)
        Text(tr("effects_preview_explanation"),style=MaterialTheme.typography.bodySmall,color=MaterialTheme.colorScheme.onSurfaceVariant)
        if(!audible) Text(tr("ui_activa_los_efectos_y_15e37a29"),style=MaterialTheme.typography.bodySmall,color=MaterialTheme.colorScheme.onSurfaceVariant)
    }
    workspaceEffectGroups.forEach { (key,cues) ->
        PreferencePanel(tr(key),InteriorIcon.REPRODUCIR) {
            cues.forEachIndexed { index,cue ->
                if(index>0)HorizontalDivider(color=MaterialTheme.colorScheme.outlineVariant.copy(alpha=.55f))
                EffectPreviewRow(cue,prefs,audible){value->scope.launch {setWorkspaceCueOverride(cue,value)}}
            }
        }
    }
}

@Composable
private fun EffectPreviewRow(cue:WorkspaceCue,prefs:WorkspaceSoundPrefs,audible:Boolean,onChoose:(String?)->Unit) {
    var show by remember{mutableStateOf(false)}
    val override=prefs.cueOverrides[cue]
    fun title(value:String?)=when(value){
        null->tr("effects_inherit",workspaceBankTitle(prefs.effectBank))
        WORKSPACE_EFFECT_MUTE->tr("effects_mute")
        else->workspaceBankTitle(value)
    }
    Column(Modifier.fillMaxWidth().padding(vertical=4.dp),verticalArrangement=Arrangement.spacedBy(4.dp)) {
        Text(cue.label,style=MaterialTheme.typography.bodyLarge,fontWeight=FontWeight.Medium)
        Row(Modifier.fillMaxWidth(),verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(8.dp)) {
            Box(Modifier.weight(1f)) {
                OutlinedButton(onClick={show=true},modifier=Modifier.fillMaxWidth().heightIn(min=48.dp),cue=null) {
                    Text(title(override),Modifier.weight(1f))
                    Text("▾")
                }
                DropdownMenu(expanded=show,onDismissRequest={show=false}) {
                    (listOf<String?>(null)+workspaceEffectBanks+WORKSPACE_EFFECT_MUTE).forEach { choice ->
                        DropdownMenuItem(text={Text(title(choice),fontWeight=if(choice==override) FontWeight.Bold else FontWeight.Normal)},
                            onClick={show=false;onChoose(choice)})
                    }
                }
            }
            OutlinedButton(enabled=audible&&effectiveWorkspaceBank(prefs,cue)!=null,modifier=Modifier.heightIn(min=48.dp),cue=null,
                onClick={playConfiguredWorkspaceCue(prefs,cue)}) {
                InteriorGlyph(InteriorIcon.REPRODUCIR,Modifier.size(18.dp))
                Spacer(Modifier.width(5.dp));Text(tr("ui_escuchar_dd30c5e6"))
            }
        }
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
