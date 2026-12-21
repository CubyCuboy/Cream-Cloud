package com.cremacloud.ui

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.luminance
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class NotchContrastTest {
    @Test
    fun readableInkAdaptsToAllNotchBackgrounds() {
        assertEquals(Color.White, notchReadableInk(Color(0xFF072B39)))
        assertEquals(Color.Black, notchReadableInk(Color(0xFFFAF0E5)))
        for (background in listOf(Color.Black, Color.White, Color(0xFF777777), Color(0xFF00395A), Color(0xFF9A9034))) {
            val bg = background.luminance()
            val fg = notchReadableInk(background).luminance()
            val ratio = (maxOf(bg, fg) + .05f) / (minOf(bg, fg) + .05f)
            assertTrue(ratio >= 4.5f, "Contraste insuficiente: $ratio")
        }
    }
}
