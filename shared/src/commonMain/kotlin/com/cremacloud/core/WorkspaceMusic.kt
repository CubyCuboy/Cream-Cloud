package com.cremacloud.core

import cremacloud.shared.generated.resources.Res

data class WorkspaceMusicTrack(val location: String, val name: String)

internal interface WorkspaceMusicPlayback {
    fun setVolume(level: Float)
    fun setLoop(enabled: Boolean)
    fun close()
}

internal expect suspend fun pickWorkspaceMusic(): WorkspaceMusicTrack?
internal expect fun startWorkspaceMusic(track: WorkspaceMusicTrack, level: Float, onFailure: () -> Unit): WorkspaceMusicPlayback
internal val coffeeTimeTrack = WorkspaceMusicTrack("builtin:coffee-time", systemMusicDefaultName)
internal val systemMusicTracks = listOf(
    coffeeTimeTrack,
    WorkspaceMusicTrack("builtin:saucer-lane-01", "Morning Pour"),
    WorkspaceMusicTrack("builtin:saucer-lane-02", "Sidewalk Bossa"),
    WorkspaceMusicTrack("builtin:saucer-lane-03", "Warm Milk"),
    WorkspaceMusicTrack("builtin:saucer-lane-04", "Corner Table"),
    WorkspaceMusicTrack("builtin:saucer-lane-05", "Rainy Window"),
    WorkspaceMusicTrack("builtin:saucer-lane-06", "Pastry Case"),
    WorkspaceMusicTrack("builtin:saucer-lane-07", "Latte Art"),
    WorkspaceMusicTrack("builtin:saucer-lane-08", "Last Order"),
    WorkspaceMusicTrack("builtin:puzzle-loops-01", "Tide Clock"),
    WorkspaceMusicTrack("builtin:puzzle-loops-02", "Quiet Library"),
    WorkspaceMusicTrack("builtin:puzzle-loops-03", "Bright Tiles"),
    WorkspaceMusicTrack("builtin:puzzle-loops-04", "Night Lab"),
    WorkspaceMusicTrack("builtin:lobby-time", "Lobby Time"),
)
private val systemAssets = systemMusicTracks.associate { it.location to
    if (it == coffeeTimeTrack) "coffee_time.wav" else "music/" + it.location.removePrefix("builtin:") + ".wav" }
internal fun bundledMusicAsset(track: WorkspaceMusicTrack): String? = systemAssets[track.location]
internal val isBundledWorkspaceTrack: (WorkspaceMusicTrack) -> Boolean = { bundledMusicAsset(it) != null }
internal fun wiiUAudioUri(file: String): String = Res.getUri("files/wiiu_audio/$file")
internal const val wiiUMusicMixGain = .25f

internal enum class WorkspaceCue(val file: String, private val labelKey: String) {
    KEY("key.wav", "core_cue_tecla"), MOVE("move.wav", "core_cue_navegar"), ACCEPT("accept.wav", "core_cue_aceptar"),
    BACK("back.wav", "core_cue_volver"), START("start.wav", "core_cue_inicio"), SUCCESS("success.wav", "core_cue_completado"),
    ERROR("error.wav", "core_cue_error"), OPEN("open.wav", "core_cue_abrir"), TAB("tab.wav", "core_cue_cambiar_pestana"),
    MARK("mark.wav", "core_cue_marcar"), UNMARK("unmark.wav", "core_cue_desmarcar"), SEARCH("search.wav", "core_cue_buscar"),
    RESULTS("results.wav", "core_cue_resultados"), PROFILE("profile.wav", "core_cue_perfil"), DISCONNECT("disconnect.wav", "core_cue_desconectar"),
    NOTCH_OPEN("notch_open.wav", "core_cue_abrir_notch"), NOTCH_CLOSE("notch_close.wav", "core_cue_cerrar_notch"),
    NOTICE_INFO("notice_info.wav", "core_cue_aviso_comun"), NOTICE_SUCCESS("notice_success.wav", "core_cue_aviso_de_exito"),
    NOTICE_ERROR("notice_error.wav", "core_cue_aviso_de_error"), NOTICE_LEAVE("notice_leave.wav", "core_cue_salida_del_aviso"),
    NOTICE_DELETE("notice_delete.wav", "core_cue_eliminar_aviso"), NOTICE_CLEAR("notice_clear.wav", "core_cue_eliminar_todos_los_avisos"),
    CONTROL_ON("control_on.wav", "core_cue_activar_opcion"), CONTROL_OFF("control_off.wav", "core_cue_desactivar_opcion");

    val label: String get() = tr(labelKey)
}

internal expect fun playWorkspaceCue(cue: WorkspaceCue, level: Float, bank: String = "system")
internal fun playWorkspaceReadyEffect(level: Float) = playWorkspaceCue(WorkspaceCue.START, level)
