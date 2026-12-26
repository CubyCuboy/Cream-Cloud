package com.cremacloud.core

import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue
import kotlinx.coroutines.runBlocking

class AccountBackupsTest {
    @Test
    fun legacyWiiUStoredDescriptorsAndJoinedProfilePaths() = runBlocking {
        // Synthetic STORED archive with data descriptors, no manifest and a missing slash.
        val compressed = java.util.Base64.getDecoder().decode("H4sIAAAAAAAA/+2VQUrDQBSG/9amLa3Lrlyp0I1gZgIGuqkguLBkk4UXSCezCLZJybyKXekVvIV4CK8huPAMLl3Kq9ZMA5XitvlgFmHy/h/eP28mDPYaPbTBHMGmBSCjmTtO0ruKioqdJQxabfXxeoUGwCvceGl0ARitZ3k25YtjUbHT8MF5e7/soA7w2nxwjgFMJ0p6Ym5yYaJbLczCkJ6KSJEYyCUR69lVm/VOt9KLlMrmKblxRKHOTWJIpzSKh6v9zsX3D6N4eK0Nddj/4OTzsQ+g/6f/4NffLIyghCZaSCl9Kb2x8KT0z6SUQmUpOyqlczKCtCE31jl/sdPN4fP+z8QhDGr1Hgovexz5pV7xUEPxbpeL7Ci6a0V+Y21uy4XlpIrCtLldbut6dg85qULvZSs9O7eStN00DqGQPm/9P5IwcJqs4sDBfQ14Wvb8C8F/Dyo9CQAA")
        val bytes = java.util.zip.GZIPInputStream(compressed.inputStream()).use { it.readBytes() }
        val cache = Files.createTempDirectory("online-test").toFile()
        var id: String? = null
        try {
            assertTrue(AccountBackups.isAccountZip(bytes))
            val backup = ReceivedBackups.add("Legacy.zip", bytes, "Wii U", "LAN", null)
            id = backup.id
            val summary = AccountBackups.list().single { it.backupId == backup.id }
            assertEquals("8000000a", summary.profiles.single().id)
            assertTrue(summary.hasCerts)
            assertTrue(cache.listFiles().orEmpty().isEmpty())
        } finally {
            id?.let { ReceivedBackups.remove(it) }
            cache.deleteRecursively()
        }
    }

    private fun createAccountZip(accountId: String = "80000001", network: String = "both"): ByteArray {
        val baos = ByteArrayOutputStream()
        ZipOutputStream(baos).use { zip ->
            fun put(path: String, bytes: ByteArray) {
                zip.putNextEntry(ZipEntry(path))
                zip.write(bytes)
                zip.closeEntry()
            }
            put("otp.bin", ByteArray(1024) { 0x42 })
            put("seeprom.bin", ByteArray(512) { 0x24 })
            put("mlc01/usr/save/system/act/$accountId/account.dat", "AccountId=Guillermo\n".encodeToByteArray())
            put("mlc01/sys/title/0005001b/10054000/content/ccerts/cert.der", "cert".encodeToByteArray())
            put(
                "creamcloud-account.json",
                """{"version":1,"type":"wiiu-account","network":"$network","hasOtp":true,"hasSeeprom":true,"hasCerts":true,"accounts":[{"id":"$accountId","name":"Guillermo"}]}"""
                    .encodeToByteArray()
            )
        }
        return baos.toByteArray()
    }

    @Test
    fun ordinaryZipOrManifestWithoutAnAccountIsNotAnAccount() {
        fun zip(vararg entries: String):ByteArray = ByteArrayOutputStream().also { buf ->
            ZipOutputStream(buf).use { z -> entries.forEach {
                z.putNextEntry(ZipEntry(it)); z.write(1); z.closeEntry()
            } }
        }.toByteArray()
        val good = "mlc01/usr/save/system/act/80000002/account.dat"
        kotlin.test.assertFalse(AccountBackups.isTransferAccountZip(zip("creamcloud-account.json")))
        kotlin.test.assertFalse(AccountBackups.isTransferAccountZip(zip("notes/readme.txt")))
        assertTrue(AccountBackups.isTransferAccountZip(zip(good)))
    }

    @Test
    fun accountReceiptRefreshesWhileLibraryIsAlreadyOpen() = runBlocking {
        val bytes = createAccountZip("80000007")
        val b = AccountBackups.importArchive("generic",bytes)
        try {
            val path=ReceivedBackups.accountReceiptPath(b.id)
            val record=com.cremacloud.testtransfer.TransferredFileRecord(
                id="remote-ticket", filename="generic",mimeType="application/octet-stream",sizeBytes=bytes.size,
                sha256=b.id,sha256Valid=true,
                direction=com.cremacloud.testtransfer.TransferDirection.DOWNLOADED_FROM_SERVER,
                peerName="Wii U",savedPath=path,storageCategory="Cuentas",previewBytes=null,timestamp=b.receivedAt)
            assertTrue(ReceivedBackups.ingestLan(record))
            assertEquals("80000007",AccountBackups.list().single{it.backupId==b.id}.profiles.single().id)
            kotlin.test.assertContentEquals(bytes,ReceivedBackups.bytes(b.id))
        } finally { ReceivedBackups.remove(b.id) }
    }

    @Test
    fun indexesLegacyAccountWithoutInstallingIt() = runBlocking {
        val tempDir = Files.createTempDirectory("cream-acct-test").toFile()
        val mlc = File(tempDir, "mlc01").apply {
            resolve("usr/save/system/act/80000001").mkdirs()
            resolve("usr/save/system/act/80000001/account.dat").writeText("AccountId=OldUser\n")
        }
        File(tempDir, "settings.xml").writeText("<content><Account><PersistentId>0</PersistentId></Account></content>")

        // A host temp directory is not an Android SAF permission. Inspect the
        // synthetic tree through the common filesystem adapter on both hosts,
        // without selecting an emulator or changing any real app preferences.
        fun emulatorSnapshot() = CemuSaves.inventory(
            LocalCemuEntry(mlc), LocalCemuEntry(tempDir), WiiUEmulator.CEMU)
        val before = emulatorSnapshot()
        var addedId: String? = null
        try {
            val zipBytes = createAccountZip("80000001", "both")
            assertTrue(AccountBackups.isAccountZip(zipBytes))

            val backup = ReceivedBackups.add("Cuenta-Guillermo-test.zip", zipBytes, "Wii U", "LAN", null)
            addedId = backup.id

            val summaries = AccountBackups.list()
            val found = summaries.firstOrNull { it.backupId == backup.id }
            assertTrue(found != null)
            assertEquals(OnlineNetwork.BOTH, found.network)
            assertTrue(found.hasOtp)
            assertTrue(found.hasSeeprom)
            assertTrue(found.hasCerts)
            assertEquals(before, emulatorSnapshot())

            assertEquals("AccountId=OldUser\n", mlc.resolve("usr/save/system/act/80000001/account.dat").readText())
            assertTrue(!File(tempDir, "otp.bin").exists() && !File(tempDir, "seeprom.bin").exists())
            assertTrue(!mlc.resolve("sys").exists())
            assertTrue(File(tempDir, "settings.xml").readText().contains("<PersistentId>0</PersistentId>"))
        } finally {
            addedId?.let { runCatching { ReceivedBackups.remove(it) } }
            tempDir.deleteRecursively()
        }
    }
}
