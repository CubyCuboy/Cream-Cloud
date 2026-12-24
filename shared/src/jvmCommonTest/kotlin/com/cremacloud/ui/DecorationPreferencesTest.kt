package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class DecorationPreferencesTest {
    @Test fun stableNamesAndLegacyDefaults() {
        assertEquals(ButtonStyle.SOLIDO,ButtonStyle.fromStored(null))
        assertEquals(ButtonStyle.FRUTIGER,ButtonStyle.fromStored("frutiger"))
        assertEquals(ButtonStyle.RETRO,ButtonStyle.fromStored("retro"))
        assertEquals(WorkspaceWallpaper.ORIGINAL,WorkspaceWallpaper.fromStored("unknown"))
        assertEquals(PanelPattern.NONE,PanelPattern.fromStored(null))
        assertEquals(11,WorkspaceWallpaper.entries.size)
        assertEquals(6,PanelPattern.entries.size)
        WorkspaceWallpaper.entries.forEach { assertEquals(it,WorkspaceWallpaper.fromStored(it.stored)) }
        PanelPattern.entries.forEach { assertEquals(it,PanelPattern.fromStored(it.stored)) }
        assertEquals(DecorationPrefs(),DecorationPrefs(WorkspaceWallpaper.ORIGINAL,PanelPattern.NONE))
        assertTrue(WorkspaceWallpaper.entries.map { it.stored }.distinct().size==WorkspaceWallpaper.entries.size)
    }
}
