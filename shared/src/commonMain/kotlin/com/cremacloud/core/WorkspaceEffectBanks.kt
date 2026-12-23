package com.cremacloud.core

/** Stable on disk. The original audio files remain untouched and are the default. */
internal val workspaceEffectBanks = listOf("system", "qvantor", "daedal", "nsfrl")
internal fun workspaceBankTitle(id: String) = when (id) {
    "qvantor" -> "Qvantor"
    "daedal" -> "DAEDAL"
    "nsfrl" -> "NSFRL"
    else -> tr("sound_bank_original")
}
internal fun WorkspaceCue.soundFile(bank: String): String {
    if (bank !in workspaceEffectBanks || bank == "system") return file
    val role = when(this) {
        WorkspaceCue.KEY -> "key"
        WorkspaceCue.MOVE -> "hover"
        WorkspaceCue.ACCEPT -> "accept"
        WorkspaceCue.BACK, WorkspaceCue.NOTCH_CLOSE, WorkspaceCue.NOTICE_LEAVE -> "back"
        WorkspaceCue.START -> "start"
        WorkspaceCue.SUCCESS, WorkspaceCue.NOTICE_SUCCESS -> "success"
        WorkspaceCue.ERROR, WorkspaceCue.NOTICE_ERROR -> "error"
        WorkspaceCue.OPEN, WorkspaceCue.NOTCH_OPEN -> "open"
        WorkspaceCue.TAB -> "tab"
        WorkspaceCue.MARK, WorkspaceCue.CONTROL_ON -> "on"
        WorkspaceCue.UNMARK, WorkspaceCue.CONTROL_OFF, WorkspaceCue.DISCONNECT,
        WorkspaceCue.NOTICE_DELETE, WorkspaceCue.NOTICE_CLEAR -> "off"
        WorkspaceCue.SEARCH -> "search"
        WorkspaceCue.RESULTS, WorkspaceCue.PROFILE, WorkspaceCue.NOTICE_INFO -> "info"
    }
    return "banks/$bank/$role.wav"
}
