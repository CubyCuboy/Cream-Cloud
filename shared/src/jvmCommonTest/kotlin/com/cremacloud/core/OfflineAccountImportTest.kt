package com.cremacloud.core

import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.file.Files
import java.util.UUID
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream
import kotlin.test.*

internal class OfflineAccountImportTest {
    private val id="80000028"
    private val nameHex="00430061006600e90000000000000000000000000000"
    private val dataHex="12".repeat(96)
    private val record=("""
        AccountInstance_20120705
        PersistentId=$id
        MiiName=$nameHex
        MiiData=$dataHex
        Uuid=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
        TransferableIdBase=abcdef1234
        AccountId=SECRET_ACCOUNT
        PrincipalId=deadbeef
        EmailAddress=secret@example.invalid
        IsPasswordCacheEnabled=1
        AccountPasswordCache=PASSWORD_CACHE
        UnknownPrivateField=PRIVATE
    """.trimIndent()+"\n").encodeToByteArray()

    private fun source(raster:MiiRaster?=null)=assertNotNull(parseOfflineMii(record,id)).copy(raster=raster)
    private fun raster():MiiRaster {
        val width=128;val height=96
        val bytes=ByteArray(width*height*4) { i -> if(i%4==3)255.toByte() else ((i*17)%251).toByte() }
        return MiiRaster(width,height,bytes)
    }

    @Test fun createsFreshOfflineAccountWithPublicMiiOnly() {
        val incoming=source()
        assertEquals("Café",incoming.name)
        val written=offlineAccountRecord("80000002",incoming,UUID.fromString("00000000-0000-4000-9000-123456789abc"))
        val text=written.decodeToString()
        assertTrue(text.contains("PersistentId=80000002"))
        assertTrue(text.contains("MiiData=$dataHex"))
        assertTrue(text.contains("MiiName=$nameHex"))
        assertTrue(text.contains("Uuid=00000000000040009000123456789abc"))
        assertFalse(listOf("SECRET_ACCOUNT","deadbeef","PASSWORD_CACHE","PRIVATE","secret@example.invalid",
            "abcdef1234","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","80000028").any { it in text })
        assertEquals("Café",parseOfflineMii(written,"80000002")?.name)
        assertNull(parseOfflineMii(record,"80000001"))
        assertNull(parseOfflineMii((record.decodeToString()+"MiiName=$nameHex\n").encodeToByteArray(),id))
        assertNull(parseOfflineMii(record.decodeToString().replace(dataHex,"0".repeat(192)).encodeToByteArray(),id))
    }

    private fun createZip(file:File,entries:List<Pair<String,ByteArray>>) {
        ZipOutputStream(file.outputStream()).use { zip ->
            for((name,bytes) in entries) {
                zip.putNextEntry(ZipEntry(name));zip.write(bytes);zip.closeEntry()
            }
        }
    }

    @Test fun archiveUsesSelectedOriginalRasterAndRejectsAmbiguousRecords() {
        val file=Files.createTempFile("account-fixture-",".zip").toFile()
        try {
            val root="mlc01/usr/save/system/act/"
            val portrait=raster()
            val entries=listOf(root+id+"/account.dat" to record,
                root+id+"/miiimg00.dat" to miiRasterTga(portrait),
                root+"80000001/miiimg00.dat" to miiRasterTga(MiiRaster(1,1,byteArrayOf(1,2,3,-1))),
                "otp.bin" to byteArrayOf(121))
            createZip(file,entries)
            ZipFile(file).use { zip ->
                val public=AccountBackups.localProfileFromZip(zip,id)
                assertEquals(128,public.raster?.width);assertEquals(96,public.raster?.height)
                assertContentEquals(portrait.rgba,public.raster?.rgba)
                val png=assertNotNull(public.portrait)
                val decoded=assertNotNull(decodeMiiRaster(png))
                assertEquals(128,decoded.width)
                assertEquals(96,decoded.height)
                assertContentEquals(portrait.rgba,decoded.rgba)
                assertEquals(MII_BYTES,decodeMiiRaw(miiRasterTga(portrait))?.size)
            }
            createZip(file,entries+(root+id+"/ACCOUNT.DAT" to record))
            ZipFile(file).use { assertFails { AccountBackups.localProfileFromZip(it,id) } }
        } finally {file.delete()}
    }

    private fun fixture(body:(File,CemuEntry,CemuEntry,CemuInstall,ByteArray)->Unit) {
        val baseDir=Files.createTempDirectory("offline-import-").toFile()
        try {
            val rootDir=baseDir.resolve("mlc01").apply { mkdir() }
            val root=LocalCemuEntry(rootDir);val base=LocalCemuEntry(baseDir)
            val old=rootDir.resolve("usr/save/system/act/80000001/account.dat")
            old.parentFile.mkdirs();old.writeText("OLD_PROFILE_UNTOUCHED")
            rootDir.resolve("usr/save/system/act/persisid.dat").writeText(
                "PersistentIdManager_20120607\nPersistentIdHead=80000028\n")
            rootDir.resolve("usr/save/00050000/101c9400/user/80000040/save.bin").apply {
                parentFile.mkdirs();writeText("Orphan save")
            }
            rootDir.resolve("usr/save/00050000/101c9400/user/80000001/save.bin").apply {
                parentFile.mkdirs();writeText("Current save")
            }
            val settings=("<content><Account><PersistentId>2147483649</PersistentId><OnlineEnabled>true</OnlineEnabled>"+
                "</Account><GameCache/><Other>Keep unchanged</Other></content>").encodeToByteArray()
            baseDir.resolve("settings.xml").writeBytes(settings)
            val install=CemuSaves.inventory(root,base)
            body(baseDir,root,base,install,settings)
        } finally {baseDir.deleteRecursively()}
    }

    @Test fun addingAccountLeavesCurrentSelectionAndAllExistingFilesUntouched()=fixture { baseDir,root,base,install,settings ->
        val incoming=source(raster())
        val plan=prepareAccountImport(root,base,install,incoming,"test",id)
        assertEquals("80000041",plan.newProfileId)
        assertTrue(plan.canMakePrimary)
        val result=installOfflineAccount(root,base,plan,incoming,false)
        assertFalse(result.primary)
        assertNull(result.settingsBackup)
        assertContentEquals(settings,baseDir.resolve("settings.xml").readBytes())
        val current=CemuSaves.inventory(root,base)
        assertEquals("80000001",current.activeProfileId)
        val created=assertNotNull(current.profiles.singleOrNull { it.id==result.profileId })
        assertEquals("Café",created.displayName)
        assertEquals(128,decodeMiiRaster(assertNotNull(created.portrait))?.width)
        assertEquals("OLD_PROFILE_UNTOUCHED",baseDir.resolve("mlc01/usr/save/system/act/80000001/account.dat").readText())
        assertEquals("Orphan save",baseDir.resolve("mlc01/usr/save/00050000/101c9400/user/80000040/save.bin").readText())
        assertEquals("Current save",baseDir.resolve("mlc01/usr/save/00050000/101c9400/user/80000001/save.bin").readText())
        assertFalse(baseDir.resolve("mlc01/usr/save/00050000/101c9400/user/80000041").exists())
    }

    @Test fun primaryAccountSwitchPreservesSettingsBackupAndExplicitOfflineService()=fixture { baseDir,root,base,install,settings ->
        val incoming=source()
        val plan=prepareAccountImport(root,base,install,incoming,"test",id)
        val result=installOfflineAccount(root,base,plan,incoming,true)
        assertTrue(result.primary)
        val backup=File(assertNotNull(result.settingsBackup))
        assertContentEquals(settings,backup.readBytes())
        val actual=CemuSaves.inventory(root,base)
        assertEquals("80000041",actual.activeProfileId)
        val newSettings=baseDir.resolve("settings.xml").readText()
        assertTrue(newSettings.contains("Other>Keep unchanged</Other>"))
        assertTrue(newSettings.contains("Service=\"0\""))
        assertTrue(newSettings.contains("OnlineEnabled>true</OnlineEnabled>"))
        assertEquals(setOf("80000001","80000041"),actual.profiles.map { it.id }.toSet())
    }

    @Test fun stalePreviewAndMissingSettingsFailClosed()=fixture { baseDir,root,base,install,settings ->
        val incoming=source()
        val plan=prepareAccountImport(root,base,install,incoming,"test",id)
        // A newly created slot invalidates the read-only preview.
        val act=baseDir.resolve("mlc01/usr/save/system/act/80000041")
        act.mkdirs();act.resolve("account.dat").writeText("external")
        assertFails { installOfflineAccount(root,base,plan,incoming,false) }
        assertEquals("external",act.resolve("account.dat").readText())
        val denied=prepareAccountImport(root,null,install,incoming,"test",id)
        assertFalse(denied.canMakePrimary)
        assertFails { installOfflineAccount(root,null,denied,incoming,true) }
        assertContentEquals(settings,baseDir.resolve("settings.xml").readBytes())
        assertFalse(baseDir.resolve("mlc01/usr/save/system/act/80000042").exists())
    }

    @Test fun providerFailureRollsBackSelectionAndNewAccount()=fixture { baseDir,root,base,install,settings ->
        val provider=object:CemuEntry by base {
            override fun child(name:String):CemuEntry? {
                val original=base.child(name)?:return null
                if(!name.startsWith(".creamcloud-settings-stage-"))return original
                return object:CemuEntry by original {
                    override fun rename(name:String) { error("Synthetic provider publish failure") }
                }
            }
        }
        val incoming=source()
        val plan=prepareAccountImport(root,provider,install,incoming,"test",id)
        assertFails { installOfflineAccount(root,provider,plan,incoming,true) }
        assertContentEquals(settings,baseDir.resolve("settings.xml").readBytes())
        assertFalse(baseDir.resolve("mlc01/usr/save/system/act/80000041").exists())
        assertEquals("OLD_PROFILE_UNTOUCHED",baseDir.resolve("mlc01/usr/save/system/act/80000001/account.dat").readText())
    }

    @Test fun interruptedProviderSelectionCanRecoverOnlyIfSettingsAbsent()=fixture { baseDir,root,base,install,settings ->
        val prior=baseDir.resolve(".creamcloud-settings-rollback-test.xml")
        assertTrue(baseDir.resolve("settings.xml").renameTo(prior))
        val plan=prepareAccountImport(root,base,install,source(),"test",id)
        assertTrue(plan.recoveryPending)
        assertFalse(plan.canMakePrimary)
        recoverAccountSettings(base)
        assertContentEquals(settings,baseDir.resolve("settings.xml").readBytes())
        assertFails { recoverAccountSettings(base) }
    }

    @Test fun utf16XmlCannotBypassExternalEntityChecks()=fixture { baseDir,root,base,install,_ ->
        // Every ASCII character is followed by NUL, escaping a UTF-8 substring
        // check if the parser subsequently auto-detects UTF-16 from the raw bytes.
        val unsafe=("<?xml version=\"1.0\" encoding=\"UTF-16LE\"?>"+
            "<!DOCTYPE content []>"+
            "<content><Account><PersistentId>2147483649</PersistentId></Account></content>")
            .toByteArray(Charsets.UTF_16LE)
        baseDir.resolve("settings.xml").writeBytes(unsafe)
        val incoming=source()
        val plan=prepareAccountImport(root,base,install,incoming,"test",id)
        assertFalse(plan.canMakePrimary)
        assertFails { installOfflineAccount(root,base,plan,incoming,true) }
        assertContentEquals(unsafe,baseDir.resolve("settings.xml").readBytes())
    }

    @Test fun identicalSettingsAtDifferentLocationInvalidatePrimaryPreview()=fixture { baseDir,root,base,install,settings ->
        val other=baseDir.resolve("different-emulator-settings").apply { mkdir() }
        other.resolve("settings.xml").writeBytes(settings)
        val incoming=source()
        val plan=prepareAccountImport(root,base,install,incoming,"test",id)
        assertFails { installOfflineAccount(root,LocalCemuEntry(other),plan,incoming,true) }
        assertContentEquals(settings,baseDir.resolve("settings.xml").readBytes())
        assertContentEquals(settings,other.resolve("settings.xml").readBytes())
        assertFalse(baseDir.resolve("mlc01/usr/save/system/act/80000041").exists())
    }

    @Test fun malformedSettingsCannotBecomePrimaryAndDoNotOverwriteExistingSettings()=fixture { baseDir,root,base,install,_ ->
        val unsafe="<!DOCTYPE content SYSTEM \"file:///private\"><content><Account><PersistentId>0</PersistentId></Account></content>"
        baseDir.resolve("settings.xml").writeText(unsafe)
        val incoming=source()
        val plan=prepareAccountImport(root,base,install,incoming,"test",id)
        assertFalse(plan.canMakePrimary)
        assertFails { installOfflineAccount(root,base,plan,incoming,true) }
        assertEquals(unsafe,baseDir.resolve("settings.xml").readText())
    }
}
