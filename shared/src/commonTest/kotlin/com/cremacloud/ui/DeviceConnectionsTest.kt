package com.cremacloud.ui

import androidx.compose.ui.graphics.Color
import com.cremacloud.WorkspaceDestination
import com.cremacloud.WorkspaceNavigationPrefs
import com.cremacloud.decodeWorkspaceNavigation
import com.cremacloud.moveNavEntry
import com.cremacloud.bottomNavSizing
import com.cremacloud.workspaceReadableInk
import com.cremacloud.homeGridColumns
import com.cremacloud.workspaceNavigation
import com.cremacloud.core.isPhysicalUsbSerial
import com.cremacloud.core.WorkspaceMusicTrack
import com.cremacloud.core.coffeeTimeTrack
import com.cremacloud.core.CemuInstall
import com.cremacloud.core.EmulatorInventory
import com.cremacloud.core.WiiUEmulator
import com.cremacloud.core.detectedEmulators
import com.cremacloud.core.CoverVariant
import com.cremacloud.core.DownloadedCover
import com.cremacloud.core.GameSystem
import com.cremacloud.core.coverMenuSystem
import com.cremacloud.core.coverStorageBreakdown
import com.cremacloud.core.visibleCoverSystems
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class DeviceConnectionsTest {
    @Test fun dragMovesOneStageAndDetailsRequireContent() {
        assertEquals(NotchStage.OPEN, notchSwipeTarget(NotchStage.CLOSED, 23f, false))
        assertEquals(NotchStage.OPEN, notchSwipeTarget(NotchStage.OPEN, 23f, false))
        assertEquals(NotchStage.DETAILS, notchSwipeTarget(NotchStage.OPEN, 23f, true))
        assertEquals(NotchStage.OPEN, notchSwipeTarget(NotchStage.DETAILS, -23f, true))
        assertEquals(NotchStage.CLOSED, notchSwipeTarget(NotchStage.OPEN, -23f, false))
    }

    @Test fun notchShowsOnlySectionsWithContent() {
        assertTrue(activeDockTabs(0, 0, 0).isEmpty())
        assertEquals(null, selectedDockTab(DockTab.DOWNLOADS, emptyList()))
        val usbOnly = activeDockTabs(0, 0, 1)
        assertEquals(listOf(DockTab.DEVICES), usbOnly)
        assertEquals(DockTab.DEVICES, selectedDockTab(DockTab.DOWNLOADS, usbOnly))
        val simultaneous = activeDockTabs(1, 2, 1)
        assertEquals(listOf(DockTab.DOWNLOADS, DockTab.UPLOADS, DockTab.DEVICES), simultaneous)
        assertEquals(DockTab.UPLOADS, selectedDockTab(DockTab.UPLOADS, simultaneous))
        assertEquals(DockTab.DOWNLOADS, selectedDockTab(DockTab.DEVICES, activeDockTabs(1, 0, 0)))
    }

    @Test fun homeUsesThePrototypeNavigationAndResponsiveColumns() {
        assertEquals(listOf(WorkspaceDestination.HOME, WorkspaceDestination.LIBRARY,
            WorkspaceDestination.CONNECTIONS, WorkspaceDestination.SETTINGS), workspaceNavigation(mobile = true))
        assertEquals(listOf(WorkspaceDestination.HOME, WorkspaceDestination.LIBRARY,
            WorkspaceDestination.CONNECTIONS, WorkspaceDestination.CLOUD, WorkspaceDestination.SETTINGS),
            workspaceNavigation(mobile = false))
        assertEquals(1, homeGridColumns(desktop = false, widthDp = 720))
        assertEquals(1, homeGridColumns(desktop = true, widthDp = 330))
        assertEquals(2, homeGridColumns(desktop = true, widthDp = 560))
        assertEquals(3, homeGridColumns(desktop = true, widthDp = 900))
    }

    @Test fun workspaceIconsStayVisibleAndVolumeUsesBothControls() {
        val pale = Color(0xFFF2E4D2)
        assertEquals(Color.Black, workspaceReadableInk(Color.White, pale))
        assertEquals(Color.White, workspaceReadableInk(Color.Black, Color(0xFF201811)))
        val cocoa = Color(0xFF503521)
        assertEquals(cocoa, workspaceReadableInk(cocoa, pale))
        assertEquals(.25f, workspaceGain(50, 50))
        assertEquals(0f, workspaceGain(0, 80))
        assertEquals(1f, workspaceGain(100, 100))
    }

    @Test fun wiiUMusicIsAvailableWithoutOverridingExistingMusicOrAutoplay() {
        val defaults = WorkspaceSoundPrefs()
        assertFalse(defaults.music)
        assertEquals(coffeeTimeTrack, workspaceSelectedTrack(defaults))
        val userTrack = WorkspaceMusicTrack("content://example/music", "Mi pista")
        assertEquals(userTrack, workspaceSelectedTrack(defaults.copy(track = userTrack)))
    }

    @Test fun systemTrackHidingAndNavigationNeverDeletesOrReplacesUserMusic() {
        val initial = WorkspaceSoundPrefs()
        val tracks = workspaceMusicTracks(initial)
        assertEquals(14, tracks.size)
        assertEquals(14, tracks.map { it.location }.distinct().size)
        assertEquals("Lobby Time", workspaceStepTrack(initial, -1)?.name)
        assertEquals("Morning Pour", workspaceStepTrack(initial, 1)?.name)
        val hidden = initial.copy(hiddenSystemTracks = tracks.map { it.location }.toSet())
        assertTrue(workspaceMusicTracks(hidden).isEmpty())
        assertEquals(null, workspaceSelectedTrack(hidden))
        assertEquals(null, workspaceStepTrack(hidden, 1))
        val user = WorkspaceMusicTrack("content://example/ambient", "Ambient")
        assertEquals(user, workspaceSelectedTrack(hidden.copy(track = user, library = listOf(user))))
    }

    @Test fun emulatorListHidesMissingCemuWhenOnlyFractalIsPresent() {
        val absent = EmulatorInventory(WiiUEmulator.CEMU, installed = false, install = null, accessUnavailable = true)
        val installed = EmulatorInventory(WiiUEmulator.FRACTAL, installed = true, install = null)
        val configured = EmulatorInventory(WiiUEmulator.CEMU, installed = false,
            install = CemuInstall("mlc01", emptyList(), emptyList()))
        assertEquals(listOf(installed), detectedEmulators(listOf(absent, installed)))
        assertEquals(emptyList(), detectedEmulators(listOf(absent)))
        assertEquals(listOf(installed, configured), detectedEmulators(listOf(installed, configured, configured)))
    }

    @Test fun coverSettingsHideDsAndKeepLegacyStorageVisibleWithoutCountingVariantsTwice() {
        assertEquals(listOf(GameSystem.WIIU, GameSystem.WII, GameSystem.N3DS), visibleCoverSystems)
        assertEquals(GameSystem.WIIU, GameSystem.DS.coverMenuSystem())
        assertEquals(GameSystem.N3DS, GameSystem.N3DS.coverMenuSystem())
        val main = DownloadedCover("ABC001", "Juego", GameSystem.WII, "variant.png", 28,
            variants = listOf(CoverVariant("cover", "es", "variant.png", 28)),
            iconPath = "icon.png", originalPath = "original.png", originalBytes = 32)
        val old = DownloadedCover("OLD001", null, GameSystem.DS, "legacy.png", 7)
        val split = coverStorageBreakdown(listOf(main, main, old))
        val wii = split.single { it.system == GameSystem.WII }
        assertEquals(1, wii.titles)
        assertEquals(2, wii.coverFiles)
        assertEquals(60L, wii.coverBytes)
        assertEquals(1, wii.icons)
        assertEquals(7L, split.single { it.system == GameSystem.DS }.coverBytes)
    }

    @Test fun navigationRemembersOrderAndCanBeHiddenWithoutForgettingEntries() {
        val restored = decodeWorkspaceNavigation("LIBRARY,LAN,LIBRARY,COVERS,unknown", mobile = true)
        assertEquals(listOf(WorkspaceDestination.LIBRARY, WorkspaceDestination.CONNECTIONS, WorkspaceDestination.COVERS), restored)
        assertEquals(listOf(WorkspaceDestination.CONNECTIONS, WorkspaceDestination.LIBRARY, WorkspaceDestination.COVERS),
            restored.moveNavEntry(WorkspaceDestination.CONNECTIONS, -1))
        assertEquals(emptyList(), decodeWorkspaceNavigation("", mobile = true))
        assertEquals(emptyList(), WorkspaceNavigationPrefs(false, restored).displayed)
        assertEquals(restored, WorkspaceNavigationPrefs(false, restored).copy(visible = true).displayed)
        assertEquals(workspaceNavigation(mobile = false), decodeWorkspaceNavigation(null, mobile = false))
    }

    @Test fun navigationFitsAvailableWidthAndKeepsTouchTargetsWhenCrowded() {
        assertFalse(bottomNavSizing(360f, 1, 1f).scroll)
        assertEquals(143f, bottomNavSizing(360f, 1, 1f).widthDp)
        assertFalse(bottomNavSizing(360f, 5, 1f).scroll)
        assertTrue(bottomNavSizing(360f, 5, 1f).compact)
        assertTrue(bottomNavSizing(320f, 6, 1f).scroll)
        assertFalse(bottomNavSizing(440f, 7, 1f).scroll)
        assertTrue(bottomNavSizing(440f, 7, 1.5f).scroll)
        assertEquals(0f, bottomNavSizing(410f, 0, 1f).widthDp)
    }

    @Test fun transfersSeparateAccountBackupsFromRegularSaveArchives() {
        assertEquals(TransferFilter.ACCOUNTS, transferCategory("Saves", account = true))
        assertEquals(TransferFilter.SAVES, transferCategory("Saves"))
        assertEquals(TransferFilter.MEDIA, transferCategory("Multimedia"))
        assertEquals(TransferFilter.ACCOUNTS, transferCategory("Cuentas"))
        assertEquals(null, transferCategory(null))
    }

    @Test fun freshAndroidInstallDoesNotSkipSetupWhenAppearanceIsRestored() {
        assertFalse(onboardingIsComplete(completed = true, started = false,
            hasLegacySetup = true, needsLocalConfirmation = true))
        assertFalse(onboardingIsComplete(completed = false, started = true,
            hasLegacySetup = true, needsLocalConfirmation = false))
        assertTrue(onboardingIsComplete(completed = true, started = true,
            hasLegacySetup = false, needsLocalConfirmation = false))
        assertTrue(onboardingIsComplete(completed = false, started = false,
            hasLegacySetup = true, needsLocalConfirmation = false))
    }

    @Test fun searchWithoutDevicesIsNotAnIncident() {
        assertTrue(isDiscoveryNoise("No se encontraron dispositivos USB."))
        assertTrue(isDiscoveryNoise("Sin respuesta en 127.0.0.1:8765."))
        assertFalse(isDiscoveryNoise("Conexión con equipo detectado: Sin respuesta en el túnel USB."))
    }

    @Test fun wirelessDebuggingIsNotDisplayedAsACable() {
        assertTrue(isPhysicalUsbSerial("USB_REAL_123"))
        assertFalse(isPhysicalUsbSerial("192.0.2.1:5555"))
        assertFalse(isPhysicalUsbSerial("adb-123._adb-tls-connect._tcp"))
        assertFalse(isPhysicalUsbSerial("emulator-5554"))
    }
}
