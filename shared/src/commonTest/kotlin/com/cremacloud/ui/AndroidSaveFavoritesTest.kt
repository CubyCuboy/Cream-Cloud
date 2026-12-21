package com.cremacloud.ui

import com.cremacloud.core.WiiUEmulator
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotEquals

class AndroidSaveFavoritesTest {
    @Test
    fun marksAndUnmarksTitleWithoutMixingEmulators() {
        val cemu = androidFavoriteKey(WiiUEmulator.CEMU, "00050000101C9400")
        val fractal = androidFavoriteKey(WiiUEmulator.FRACTAL, "00050000101c9400")
        assertNotEquals(cemu, fractal)
        assertEquals(cemu, androidFavoriteKey(WiiUEmulator.CEMU, "00050000101c9400"))
        val first = toggledFavorite(emptySet(), cemu)
        assertEquals(setOf(cemu), first)
        assertEquals(setOf(cemu, fractal), toggledFavorite(first, fractal))
        assertEquals(emptySet(), toggledFavorite(first, cemu))
    }
}

