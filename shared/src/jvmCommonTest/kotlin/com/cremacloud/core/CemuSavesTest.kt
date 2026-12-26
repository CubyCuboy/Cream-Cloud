package com.cremacloud.core

import com.cremacloud.testtransfer.LanSaveTree
import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertFalse
import kotlin.test.assertFailsWith

class CemuSavesTest {
    @Test
    fun unnamedSaveUsesGameTitleWithoutChangingProfile() {
        val path = "Mi juego/Perfil/mlc01/usr/save/00050000/10190000/user/8000000a/data.bin"
        val bytes = LanSaveTree.encode(listOf(LanSaveTree.Entry(path, false, byteArrayOf(1), 0, 1)))
        val input = com.cremacloud.testtransfer.PickedTestFile("  ", LanSaveTree.MIME, bytes)
        val output = LanSaveTree.forTransfer(input)
        assertEquals("Mi juego", output.filename)
        assertEquals(path, LanSaveTree.decode(output.bytes).single().path)
    }

    @Test
    fun inventoryIncludesExternalSavesButExcludesEmptyProfiles() {
        val base = Files.createTempDirectory("cream-cemu-library").toFile()
        try {
            val mlc = base.resolve("mlc01")
            fun write(relative: String, contents: String = "fixture") {
                base.resolve(relative).apply { parentFile.mkdirs(); writeText(contents) }
            }
            write("mlc01/usr/title/00050000/10190000/code/game.rpx")
            write("mlc01/usr/title/00050000/10190000/meta/meta.xml",
                "<menu><longname_es>Nombre del juego</longname_es><product_code>WUP-P-ABCE</product_code></menu>")
            for (id in listOf("10190000", "10190001", "10190002", "10190003")) {
                write("mlc01/usr/save/00050000/$id/user/80000001/save.dat")
            }
            mlc.resolve("usr/save/00050000/10190000/user/80000002").mkdirs()
            write("games/external.wua")
            write("title_list_cache.xml", """
                <title_list>
                    <title titleId="0005000010190001"><name>Juego externo</name><path>games/external.wua</path></title>
                    <title titleId="0005000010190002"><name>Juego borrado</name><path>games/deleted.wua</path></title>
                </title_list>
            """.trimIndent())

            write("mlc01/usr/save/00050000/101c9500/user/80000001/0/game_data.sav")
            val titles = CemuSaves.inventory(LocalCemuEntry(mlc), LocalCemuEntry(base)).titles.associateBy { it.id }
            assertEquals(setOf("0005000010190000", "0005000010190001", "0005000010190002", "0005000010190003", "00050000101c9500"), titles.keys)
            val installed = assertNotNull(titles["0005000010190000"])
            assertEquals("Nombre del juego", installed.name)
            assertEquals("WUP-P-ABCE", installed.productCode)
            assertEquals(listOf("80000001"), installed.saves)
            assertEquals("The Legend of Zelda: Breath of the Wild", titles["00050000101c9500"]?.name)
            assertEquals("WUP-P-ALZP", titles["00050000101c9500"]?.productCode)
            assertEquals("Juego externo", titles["0005000010190001"]?.name)
        } finally {
            base.deleteRecursively()
        }
    }

    @Test
    fun readsCemuSettingsWithoutAcceptingDocumentTypes() {
        val file = Files.createTempFile("cream-cemu-settings", ".xml").toFile()
        try {
            file.writeText("<content><mlc_path>D:/Juegos &amp; datos/mlc01</mlc_path></content>")
            assertEquals("D:/Juegos & datos/mlc01", cemuXmlValue(LocalCemuEntry(file), "mlc_path"))
            file.writeText("<!DOCTYPE content><content><mlc_path>mlc01</mlc_path></content>")
            assertNull(cemuXmlValue(LocalCemuEntry(file), "mlc_path"))
        } finally {
            file.delete()
        }
    }

    @Test
    fun writesToSelectedProfileAndRetainsExistingSave() {
        val user = Files.createTempDirectory("cream-cemu-user").toFile()
        try {
            val old = user.resolve("80000001").apply { mkdir() }
            old.resolve("old.dat").writeText("original")
            val bytes = "restaurado".encodeToByteArray()
            val entry = LanSaveTree.Entry(
                "Juego/Perfil/mlc01/usr/save/00050000/10190000/user/80000008/sub/save.dat",
                false, bytes, 0, bytes.size
            )
            val previous = assertNotNull(installCemuProfile(
                LocalCemuEntry(user), "80000001", LanSaveTree.decode(LanSaveTree.encode(listOf(entry)))
            ))
            assertEquals("restaurado", old.resolve("sub/save.dat").readText())
            assertFalse(old.resolve("old.dat").exists())
            assertEquals("original", java.io.File(previous, "old.dat").readText())
        } finally {
            user.deleteRecursively()
        }
    }
    @Test
    fun putsTheOriginalProfileBackIfPublishingTheNewOneFails() {
        val user = Files.createTempDirectory("cream-cemu-rollback").toFile()
        try {
            val old = user.resolve("80000001").apply { mkdir() }
            old.resolve("save.dat").writeText("original")
            val folder = LocalCemuEntry(user)
            val refusingDestination = object : CemuEntry by folder {
                override fun create(name: String, directory: Boolean): CemuEntry {
                    val created = folder.create(name, directory)
                    return object : CemuEntry by created {
                        override fun rename(name: String) {
                            error("No se pudo publicar la carpeta nueva.")
                        }
                    }
                }
            }
            val bytes = "nuevo".encodeToByteArray()
            val entry = LanSaveTree.Entry(
                "Juego/Perfil/mlc01/usr/save/00050000/10190000/user/80000008/save.dat",
                false, bytes, 0, bytes.size
            )
            assertFailsWith<IllegalStateException> { installCemuProfile(refusingDestination, "80000001", listOf(entry)) }
            assertEquals("original", old.resolve("save.dat").readText())
            assertEquals(listOf("80000001"), user.list()?.toList())
        } finally {
            user.deleteRecursively()
        }
    }

    @Test
    fun extractionKeepsLocalIdAndCommonSeparate() {
        val user = Files.createTempDirectory("cream-cemu-extract").toFile()
        try {
            user.resolve("80000001").apply { mkdir() }.resolve("game.dat").writeText("partida")
            user.resolve("common").apply { mkdir() }.resolve("shared.dat").writeText("común")
            val title = CemuTitle("0005000010190000", "Juego de prueba")
            val entries = gatherProfile(LocalCemuEntry(user), title, "80000001", includeCommon = true)
            assertEquals(setOf("80000001", "common"), entries.map { it.profile }.toSet())
            assertEquals("partida", user.resolve("80000001/game.dat").readText())
            assertFalse(user.resolve("80000020").exists())
        } finally {
            user.deleteRecursively()
        }
    }

    @Test
    fun roundTripTwoEmulatorsAndTwoTitlesWithoutChangingOriginal() = kotlinx.coroutines.runBlocking {
        val base = Files.createTempDirectory("cream-round-trip").toFile()
        try {
            val ids = listOf("101c9400","10190002")
            fun user(emu: String, id: String) = base.resolve("$emu/mlc01/usr/save/00050000/$id/user")
            fun store(emu: String, id: String, profile: String, text: String) =
                user(emu, id).resolve("$profile/0/save").apply { parentFile.mkdirs(); writeText(text) }
            fun root(emu: String) = LocalCemuEntry(base.resolve("$emu/mlc01"))
            fun inventory(emu: String, emulator: WiiUEmulator) =
                CemuSaves.inventory(root(emu), LocalCemuEntry(base.resolve(emu)), emulator)
            for (emu in listOf("Cemu","Fractal","Console")) {
                for (profile in listOf("80000001","80000028")) {
                    val act = base.resolve("$emu/mlc01/usr/save/system/act/$profile")
                    act.mkdirs()
                    act.resolve("account.dat").createNewFile()
                }
                base.resolve("$emu/settings.xml").writeText(
                    "<content><Account><PersistentId>2147483688</PersistentId></Account></content>")
                for (id in ids) {
                    store(emu,id,"80000001","other")
                    store(emu,id,"80000028","$emu-$id")
                    store(emu,id,"common","shared-$emu")
                    store(emu,id,"80000099","orphan")
                }
            }
            val receipts = base.resolve("receipts")
            val console = inventory("Console",WiiUEmulator.CEMU)
            val original = ReceivedBackups.receiveProfile("Console","Wii U",
                collectSaves(root("Console"),console,null,"80000028",true),receipts)
            assertEquals(2, original.games.size)
            for (emulator in WiiUEmulator.entries) {
                val name = emulator.label
                val install = inventory(name, emulator)
                assertEquals(emulator, install.emulator)
                assertEquals(listOf("80000001","80000028"),install.profiles.map { it.id })
                assertEquals("80000028",install.activeProfileId)
                val source = ReceivedBackups.saveItems(original.id,receipts)
                assertFailsWith<IllegalArgumentException> {
                    restoreSaves(root(name),install,original.games,"80000028","80000099",true,source)
                }
                val previous = restoreSaves(root(name),install,original.games,"80000028","80000001",true,source)
                assertEquals(4,previous.size)
                assertEquals("other",java.io.File(previous.first(),"0/save").readText())
                for (id in ids) {
                    assertEquals("Console-$id", user(name,id).resolve("80000001/0/save").readText())
                    assertEquals("$name-$id", user(name,id).resolve("80000028/0/save").readText())
                    assertEquals("shared-Console", user(name,id).resolve("common/0/save").readText())
                }
                store(name,ids.first(),"80000001","progress-$name")
                val update = ReceivedBackups.receiveProfile("Update",name,
                    collectSaves(root(name),install,null,"80000001",false),receipts)
                assertEquals(setOf("80000001"),update.games.flatMap { it.profiles }.map { it.id }.toSet())
                restoreSaves(root("Console"),console,update.games,"80000001","80000028",false,
                    ReceivedBackups.saveItems(update.id,receipts))
                assertEquals("progress-$name",user("Console",ids.first()).resolve("80000028/0/save").readText())
                assertEquals("Console-101c9400", ReceivedBackups.saveItems(original.id,receipts)
                    .first { it.game.endsWith("101c9400") && it.profile=="80000028" && !it.directory }
                    .open!!.invoke().bufferedReader().use { it.readText() })
            }
        } finally {
            base.deleteRecursively()
        }
    }

    @Test
    fun restoreCreatesVerifiedBrowsableSafetyVersionBeforePublication() = kotlinx.coroutines.runBlocking {
        val workspace = Files.createTempDirectory("cream-history-fixture").toFile()
        try {
            val user = workspace.resolve("user").apply { mkdir() }
            val target = user.resolve("80000001").apply { mkdir() }
            target.resolve("data").writeText("original")
            target.resolve("empty").mkdir()
            val receipts = workspace.resolve("history")
            val game = CemuTitle("0005000010190000", "Test Game")
            val entry = SaveItem("Test Game/Profile/mlc01/usr/save/00050000/10190000/user/80000028/data") {
                "received".byteInputStream()
            }
            var safety: ReceivedBackup? = null
            val folder = LocalCemuEntry(user)
            assertEquals(SaveVersionComparison(0,1,0,0),
                compareSaveFiles(LocalCemuEntry(target),listOf(entry)))
            assertEquals("original", target.resolve("data").readText())
            installSaves(listOf(SaveDestination(folder, "80000001", listOf(entry)) { snapshot ->
                safety = ReceivedBackups.receiveSafetyProfile(folder, game, "80000001", "Profile",
                    "Cemu", snapshot, receipts)
            }))
            assertEquals("received", target.resolve("data").readText())
            val prior = assertNotNull(safety)
            assertEquals("Antes de restaurar", prior.transport)
            val contents = ReceivedBackups.saveItems(prior.id, receipts)
            assertEquals("original", contents.single { !it.directory }.open!!.invoke().bufferedReader().use { it.readText() })
            assertNotNull(contents.singleOrNull { it.directory && it.path.endsWith("/empty") })
            // A failing backup cannot enter publication; the new save remains intact.
            assertFailsWith<IllegalStateException> {
                installSaves(listOf(SaveDestination(folder, "80000001", contents) { error("no history space") }))
            }
            assertEquals("received", target.resolve("data").readText())
            // Restoring the version produces another independently verified safety version.
            installSaves(listOf(SaveDestination(folder, "80000001", contents) { snapshot ->
                ReceivedBackups.receiveSafetyProfile(folder, game, "80000001", "Profile", "Cemu", snapshot, receipts)
            }))
            assertEquals("original", target.resolve("data").readText())
            assertEquals(SaveVersionComparison(0,0,0,1),
                compareSaveFiles(LocalCemuEntry(target),contents))
            assertEquals(true,target.resolve("empty").isDirectory)
            assertEquals(2,receipts.listFiles().orEmpty().count { it.isDirectory && !it.name.startsWith(".") })
        } finally {
            workspace.deleteRecursively()
        }
    }

    @Test
    fun publicationFailureRollsBackAllTitles() {
        val base = Files.createTempDirectory("cream-batch").toFile()
        try {
            val plans = (1..2).map { i ->
                val user = base.resolve("$i").apply { mkdir() }
                user.resolve("80000001").apply { mkdir() }.resolve("a").writeText("original")
                val folder = LocalCemuEntry(user)
                val destination = if (i==1) folder else object : CemuEntry by folder {
                    override fun create(name: String, directory: Boolean): CemuEntry {
                        val f = folder.create(name,directory)
                        return object : CemuEntry by f {
                            override fun rename(name: String) { error("denied") }
                        }
                    }
                }
                SaveDestination(destination,"80000001",listOf(SaveItem(
                    "Juego/Perfil/mlc01/usr/save/00050000/1019000$i/user/80000028/partida"
                ) { "nuevo".byteInputStream() }))
            }
            assertFailsWith<IllegalStateException> { installSaves(plans) }
            for (i in 1..2) {
                assertEquals("original", base.resolve("$i/80000001/a").readText())
                assertEquals(listOf("80000001"), base.resolve("$i").list()?.toList())
            }
        } finally {
            base.deleteRecursively()
        }
    }
}
