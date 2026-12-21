package com.cremacloud.core

import cremacloud.shared.generated.resources.Res

data class WorkspaceMusicTrack(val location: String, val name: String)

internal interface WorkspaceMusicPlayback {
    fun setVolume(level: Float)
    fun close()
}

internal expect suspend fun pickWorkspaceMusic(): WorkspaceMusicTrack?
internal expect fun startWorkspaceMusic(track: WorkspaceMusicTrack, level: Float, onFailure: () -> Unit): WorkspaceMusicPlayback
internal val coffeeTimeTrack = WorkspaceMusicTrack("builtin:coffee-time", "Coffee Time · Wii U")
internal val isBundledWorkspaceTrack: (WorkspaceMusicTrack) -> Boolean = { it.location == coffeeTimeTrack.location }
internal fun wiiUAudioUri(file: String): String = Res.getUri("files/wiiu_audio/$file")
internal const val wiiUMusicMixGain = .25f

internal enum class WorkspaceCue(val file: String, val label: String) {
    KEY("key.wav", "Tecla"), MOVE("move.wav", "Navegar"), ACCEPT("accept.wav", "Aceptar"),
    BACK("back.wav", "Volver"), START("start.wav", "Inicio"), SUCCESS("success.wav", "Completado"),
    ERROR("error.wav", "Error"), OPEN("open.wav", "Abrir"), TAB("tab.wav", "Cambiar pestaña"),
    MARK("mark.wav", "Marcar"), UNMARK("unmark.wav", "Desmarcar"), SEARCH("search.wav", "Buscar"),
    RESULTS("results.wav", "Resultados"), PROFILE("profile.wav", "Perfil"), DISCONNECT("disconnect.wav", "Desconectar"),
    NOTCH_OPEN("notch_open.wav", "Abrir notch"), NOTCH_CLOSE("notch_close.wav", "Cerrar notch"),
    NOTICE_INFO("notice_info.wav", "Aviso común"), NOTICE_SUCCESS("notice_success.wav", "Aviso de éxito"),
    NOTICE_ERROR("notice_error.wav", "Aviso de error"), NOTICE_LEAVE("notice_leave.wav", "Salida del aviso"),
    NOTICE_DELETE("notice_delete.wav", "Eliminar aviso"), NOTICE_CLEAR("notice_clear.wav", "Eliminar todos los avisos"),
    CONTROL_ON("control_on.wav", "Activar opción"), CONTROL_OFF("control_off.wav", "Desactivar opción")
}

internal expect fun playWorkspaceCue(cue: WorkspaceCue, level: Float)
internal fun playWorkspaceReadyEffect(level: Float) = playWorkspaceCue(WorkspaceCue.START, level)
