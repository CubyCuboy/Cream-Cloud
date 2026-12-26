package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertTrue
import kotlin.test.assertFalse

class MusicFocusGateTest {
    @Test fun foregroundAndFocusNeverOverrideUserIntent() {
        val gate = MusicFocusGate()
        gate.prepared = true
        gate.enabled = true
        gate.foreground = true
        assertFalse(gate.shouldPlay)
        gate.focused = true
        assertTrue(gate.shouldPlay)
        gate.foreground = false
        assertFalse(gate.shouldPlay)
        gate.foreground = true
        gate.focused = false
        assertFalse(gate.shouldPlay)
        gate.focused = true
        assertTrue(gate.shouldPlay)
        gate.enabled = false
        assertFalse(gate.shouldPlay)
        gate.foreground = false
        gate.foreground = true
        assertFalse(gate.shouldPlay)
    }
}
