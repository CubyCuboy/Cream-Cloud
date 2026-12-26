package com.cremacloud.ui

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.luminance
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class AppearanceModeTest {
    @Test fun systemIsDefaultAndTracksSystemWhileExplicitModesOverride() {
        for (stored in listOf(null, "", "old-palette", "invalid")) {
            assertEquals(AppearanceMode.SYSTEM, AppearanceMode.fromStored(stored))
        }
        for (mode in AppearanceMode.entries) assertEquals(mode, AppearanceMode.fromStored(mode.storageValue))
        assertFalse(AppearanceMode.SYSTEM.isDark(false))
        assertTrue(AppearanceMode.SYSTEM.isDark(true))
        assertFalse(AppearanceMode.LIGHT.isDark(true))
        assertTrue(AppearanceMode.DARK.isDark(false))
    }

    @Test fun everyPaletteKeepsDistinctLightAndDarkSurfacesAndReadableRoles() {
        for (dark in listOf(false, true)) {
            val variants = CremaAppTheme.entries.map { it.colorScheme(dark) }
            assertEquals(CremaAppTheme.entries.size, variants.map { it.primary }.toSet().size)
            for ((index, s) in variants.withIndex()) {
                val name = CremaAppTheme.entries[index].name + " dark=" + dark
                if (dark) assertTrue(s.background.luminance() < .25f, name)
                else assertTrue(s.background.luminance() > .65f, name)
                val foregroundBackgrounds = listOf(
                    s.onPrimary to s.primary, s.onSecondary to s.secondary, s.onTertiary to s.tertiary,
                    s.onPrimaryContainer to s.primaryContainer, s.onSecondaryContainer to s.secondaryContainer,
                    s.onTertiaryContainer to s.tertiaryContainer, s.onBackground to s.background,
                    s.onSurface to s.surface, s.onSurfaceVariant to s.surfaceVariant,
                    s.onSurface to s.surfaceContainerLowest, s.onSurface to s.surfaceContainerLow,
                    s.onSurface to s.surfaceContainer, s.onSurface to s.surfaceContainerHigh,
                    s.onSurface to s.surfaceContainerHighest, s.primary to s.background,
                    s.primary to s.surface, s.secondary to s.surface, s.tertiary to s.surface,
                    s.onError to s.error, s.onErrorContainer to s.errorContainer,
                    s.inverseOnSurface to s.inverseSurface, s.inversePrimary to s.inverseSurface,
                    s.onPrimaryFixed to s.primaryFixedDim, s.onSecondaryFixed to s.secondaryFixedDim,
                    s.onTertiaryFixed to s.tertiaryFixedDim
                )
                foregroundBackgrounds.forEachIndexed { role, (fg, bg) ->
                    assertTrue(themeContrast(fg,bg) >= 4.5f, name + " role=" + role + " ratio=" + themeContrast(fg,bg))
                }
                assertTrue(themeContrast(themeInk(s.primary), s.primary) >= 4.5f)
            }
        }
        for (palette in CremaAppTheme.entries) {
            assertEquals(palette.colorScheme(false).primaryFixed, palette.colorScheme(true).primaryFixed)
        }
        assertEquals(Color.White, themeInk(Color.Black))
        assertEquals(Color.Black, themeInk(Color.White))
    }
}
