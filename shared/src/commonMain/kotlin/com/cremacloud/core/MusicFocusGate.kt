package com.cremacloud.core

/** User intent and Android audio permission are separate. Focus changes must
 * never turn a disabled preference back on. */
internal class MusicFocusGate {
    var foreground = false
    var prepared = false
    var enabled = false
    var focused = false
    val shouldPlay get() = foreground && prepared && enabled && focused
}
