package com.cremacloud.ui

import com.cremacloud.core.DRIVE_FOLDER_MIME
import com.cremacloud.core.DriveAccount
import com.cremacloud.core.DriveAuthorization
import com.cremacloud.core.DriveFile
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.yield
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class DriveBrowserTest {
    private fun entry(id: String, name: String, folder: Boolean = true) = DriveFile(
        id, name, if (folder) DRIVE_FOLDER_MIME else "application/zip",
        !folder, false, false, false
    )

    @Test
    fun foldersPrecedeFilesAndNamesSortWithinEachGroup() {
        val entries = listOf(entry("b", "Beta", false), entry("z", "zeta"),
            entry("a", "alpha"), entry("c", "Clara", false))
        assertEquals(listOf("a", "z", "b", "c"), orderedDriveFiles(entries).map { it.id })
        assertTrue(orderedDriveFiles(emptyList()).isEmpty())
    }

    @Test
    fun keepsLastKnownListingWhenTheConnectionIsLost() = runBlocking {
        val account = DriveAccount("fixture@example.invalid", "root")
        val auth = object : DriveAuthorization {
            override fun savedAccount() = account
            override suspend fun signIn(): String? = null
            override suspend fun accessToken(account: DriveAccount) = "test-token"
            override fun rememberAccount(account: DriveAccount) = Unit
            override suspend fun signOut() = Unit
        }
        val item = entry("partida", "Mi partida", false)
        var online = true
        val drive = DriveConnection(auth, this) { _, _ ->
            check(online) { "Sin red" }
            listOf(item)
        }
        drive.refresh()
        while (drive.busy) yield()
        assertFalse(drive.cachedView)
        online = false
        drive.refresh()
        while (drive.busy) yield()
        assertTrue(drive.cachedView)
        assertEquals(listOf(item), drive.files)
        online = true
        drive.refresh()
        while (drive.busy) yield()
        assertFalse(drive.cachedView)
    }

    @Test
    fun browseAncestorsPreservesCurrentListingDuringFailureAndRetries() = runBlocking {
        val first = entry("first", "Saves")
        val second = entry("second", "Mi carpeta")
        val leaf = entry("leaf", "Hoja")
        val document = entry("doc", "Datos", false)
        val account = DriveAccount("fixture@example.invalid", "root")
        val auth = object : DriveAuthorization {
            override fun savedAccount() = account
            override suspend fun signIn(): String? = error("No interactive sign-in")
            override suspend fun accessToken(account: DriveAccount) = "test-token"
            override fun rememberAccount(account: DriveAccount) = Unit
            override suspend fun signOut() = Unit
        }
        val requested = mutableListOf<String>()
        var failLeaf = true
        val drive = DriveConnection(auth, this) { _, id ->
            requested += id
            when (id) {
                "root" -> listOf(first, document)
                "first" -> listOf(second)
                "second" -> listOf(leaf)
                "leaf" -> if (failLeaf) error("Fallo simulado") else emptyList()
                else -> error("Unexpected directory")
            }
        }
        suspend fun settle() { while (drive.busy) yield() }
        drive.refresh()
        settle()
        drive.openFolder(document)
        drive.openFolder(second)
        assertEquals(listOf("root"), requested)
        assertEquals(listOf(first), drive.libraryLocations)
        drive.goToLocation(entry("outside", "Saves"))
        assertEquals(listOf("root"), requested)
        drive.goToLocation(first)
        settle()
        drive.openFolder(second)
        settle()
        assertEquals(listOf("first", "second"), drive.folderTrail.map { it.id })
        drive.openFolder(leaf)
        settle()
        assertEquals("second", drive.browseKey)
        assertEquals(listOf(leaf), drive.files)
        assertNotNull(drive.browseError)
        failLeaf = false
        drive.retryIncident()
        settle()
        assertEquals("leaf", drive.browseKey)
        assertTrue(drive.files.orEmpty().isEmpty())
        assertNull(drive.browseError)
        drive.goToAncestor(1)
        settle()
        assertEquals("first", drive.browseKey)
        drive.refresh()
        settle()
        assertEquals("first", drive.browseKey)
        assertEquals(listOf(second), drive.files)
        drive.goUp()
        settle()
        assertFalse(drive.insideSubfolder)
        drive.goUp()
        settle()
        assertEquals(listOf("root", "first", "second", "leaf", "leaf", "first", "first", "root"), requested)
    }
}

