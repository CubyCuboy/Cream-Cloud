package com.cremacloud.ui

import com.cremacloud.core.WorkspaceMusicTrack
import kotlin.test.Test
import kotlinx.coroutines.flow.first
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue
import androidx.compose.ui.graphics.Color
import com.cremacloud.core.WorkspaceCue

class WorkspaceSoundsTest {
    @Test fun namesAndPathsKeepColonsAndUnicode() {
        val track = WorkspaceMusicTrack("C:/Audio/Café.wav", "Café ☕: tarde")
        assertEquals(track, decodeWorkspaceTrack(encodeWorkspaceTrack(track)))
    }

    @Test fun invalidRecordsAreNotPlayed() {
        listOf("", "bad", "0:x", "10:x", "-1:x", "1:x").forEach {
            assertNull(decodeWorkspaceTrack(it))
        }
    }
    @Test fun notchOnlyPlaysWhenCrossingTheClosedBoundary() {
        assertEquals(WorkspaceCue.NOTCH_OPEN, notchMovementCue(false, true))
        assertEquals(WorkspaceCue.NOTCH_CLOSE, notchMovementCue(true, false))
        assertNull(notchMovementCue(true, true))
        assertNull(notchMovementCue(false, false))
    }

    @Test fun noticeCuesAreDistinctAndOldHistoryStillReads() {
        assertEquals(4, (NoticeTone.entries.map { it.arrival.file } + noticeDepartureCue.file).distinct().size)
        val stored = listOf(
            WorkspaceNotice("Archivo recibido", false, tone = NoticeTone.SUCCESS),
            WorkspaceNotice("Archivo pendiente", true, tone = NoticeTone.INFO),
            WorkspaceNotice("Error de conexión", true, tone = NoticeTone.ERROR)
        )
        assertEquals(stored, decodeWorkspaceNotices(encodeWorkspaceNotices(stored)))
        assertEquals(listOf(WorkspaceNotice("Incidente anterior", true)), decodeWorkspaceNotices("1Incidente anterior"))
    }

    @Test fun aeroHoverFollowsTheReadableInkInsteadOfAlwaysDarkening() {
        val light = aeroButtonStateLayer(Color.White, pressed = false, hovered = true, focused = false)
        val dark = aeroButtonStateLayer(Color.Black, pressed = false, hovered = true, focused = false)
        assertEquals(1f, light.red, .001f)
        assertEquals(0f, dark.red, .001f)
        assertTrue(light.alpha in .07f..0.12f)
        assertEquals(0f, aeroButtonStateLayer(Color.White, false, false, false).alpha)
    }
    @Test fun destructiveAndToggleEffectsAreDistinctFromPassiveDismissal() {
        val effects = listOf(
            WorkspaceCue.NOTICE_DELETE, WorkspaceCue.NOTICE_CLEAR, noticeDepartureCue,
            WorkspaceCue.CONTROL_ON, WorkspaceCue.CONTROL_OFF
        )
        assertEquals(effects.size, effects.map { it.file }.toSet().size)
        assertEquals(0f, workspaceGain(0, 100))
        assertEquals(0f, workspaceGain(100, 0))
    }
    @Test fun noticeRemovalIsScopedIdempotentAndKeepsOtherPreferences() = kotlinx.coroutines.runBlocking {
        val dir = java.nio.file.Files.createTempDirectory("creamcloud-notices-test-").toFile()
        val file = dir.resolve("temp.preferences_pb")
        val job = kotlinx.coroutines.SupervisorJob()
        val scope = kotlinx.coroutines.CoroutineScope(job + kotlinx.coroutines.Dispatchers.IO)
        val store = androidx.datastore.preferences.core.PreferenceDataStoreFactory.create(scope = scope) { file }
        val another = androidx.datastore.preferences.core.stringPreferencesKey("unrelated_setting")
        try {
            kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                store.updateData { it.toMutablePreferences().apply { this[another] = "keep" } }
                recordWorkspaceNotices(listOf("Primer aviso", "Segundo aviso"), store = store)
                assertTrue(deleteWorkspaceNotice("Primer aviso", store))
                assertTrue(!deleteWorkspaceNotice("Primer aviso", store))
                assertTrue(clearWorkspaceNotices(store))
                assertTrue(!clearWorkspaceNotices(store))
                assertEquals("keep", store.data.first()[another])
            }
        } finally {
            job.cancel()
            job.join()
            file.delete()
            dir.delete()
        }
    }
}
