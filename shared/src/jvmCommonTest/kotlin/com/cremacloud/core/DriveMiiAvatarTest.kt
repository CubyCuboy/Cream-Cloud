package com.cremacloud.core

import java.io.ByteArrayOutputStream
import java.util.zip.ZipOutputStream
import java.util.zip.ZipEntry
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

internal class DriveMiiAvatarTest {
    private val rgba=ByteArray(MII_BYTES){i -> if(i%4==3) 255.toByte() else (i%256).toByte()}
    @Test fun authenticBoundedRecordAndLegacyCompatibility() {
        val avatar=checkNotNull(driveMiiFromRaw("80000001",rgba))
        val marker=DriveCloudRecord.encode(mapOf("kind" to "account","uploadedFrom" to "PC"),avatar)
        assertTrue(marker.size<=DRIVE_RECORD_LIMIT)
        val record=checkNotNull(DriveCloudRecord.decode(marker))
        assertEquals(avatar,record.miiAvatar)
        assertTrue(record.properties().keys.none { it.startsWith("mii") })
        assertNull(DriveCloudRecord.decode(DriveCloudRecord.encode(mapOf("kind" to "save"),avatar))?.miiAvatar)
        assertNull(DriveCloudRecord.decode(DriveCloudRecord.encode(mapOf("kind" to "account")))?.miiAvatar)
        assertNull(validatedDriveMii("00000001",avatar.rgbaBase64,avatar.sha256))
        assertNull(validatedDriveMii(avatar.profileId,avatar.rgbaBase64.dropLast(1),avatar.sha256))
        assertNull(validatedDriveMii(avatar.profileId,avatar.rgbaBase64,"0".repeat(64)))
        assertNull(driveMiiFromRaw("80000001",ByteArray(MII_BYTES)))
        assertTrue(driveMiiPng(avatar)!!.size>32)
    }
    @Test fun nativeV2ExtensionBoundToValidatedLegacy() {
        val legacy=checkNotNull(driveMiiFromRaw("80000001",rgba))
        val raster=MiiRaster(96,96,ByteArray(96*96*4){ i -> if(i%4==3) -1 else (i%23).toByte() })
        val avatar=driveMiiWithRaster(legacy,raster)
        assertEquals(96,avatar.high?.side)
        val description=checkNotNull(highMiiDescription(avatar))
        assertEquals(avatar,withHighMiiDescription(legacy,description))
        assertEquals(legacy,withHighMiiDescription(legacy,description.replace("80000001","80000002")))
        assertEquals(legacy,withHighMiiDescription(legacy,description.replace(avatar.high!!.sha256,"0".repeat(64))))
        assertEquals(96,decodeMiiRaster(checkNotNull(driveMiiPng(avatar)))?.width)
        val marker=DriveCloudRecord.encode(mapOf("kind" to "account"),avatar)
        assertEquals(legacy,DriveCloudRecord.decode(marker)?.miiAvatar)
    }
    private fun tga(red:Byte):ByteArray {
        val b=ByteArray(22)
        b[2]=2;b[12]=1;b[14]=1;b[16]=32;b[17]=0x28
        b[18]=10;b[19]=20;b[20]=red;b[21]=(-1).toByte()
        return b
    }
    private fun archive(vararg entries:Pair<String,ByteArray>):ByteArray {
        val data=ByteArrayOutputStream()
        ZipOutputStream(data).use { zip -> entries.forEach { (name,bytes) ->
            zip.putNextEntry(ZipEntry(name));zip.write(bytes);zip.closeEntry()
        } }
        return data.toByteArray()
    }
    @Test fun offlineAccountExportDoesNotCopyCredentials() = kotlinx.coroutines.runBlocking {
        val base="mlc01/usr/save/system/act/80000001/"
        val public=OfflineMiiSource("Cuby","01".repeat(96),"0043007500620079"+"0000".repeat(7))
        val record=offlineAccountRecord("80000001",public).decodeToString()+"\nAccountPassword=syntheticSecret\n"
        val original=archive(base+"account.dat" to record.encodeToByteArray(),base+"miiimg00.dat" to tga(55),
            "otp.bin" to byteArrayOf(42), "seeprom.bin" to byteArrayOf(31))
        val offline=AccountBackups.prepareExport(original,false)
        assertTrue(AccountBackups.isAccountArchive(offline))
        val entries=mutableMapOf<String,ByteArray>()
        java.util.zip.ZipInputStream(offline.inputStream()).use { stream ->
            while(true) { val entry=stream.nextEntry ?: break; entries[entry.name]=stream.readBytes() }
        }
        assertNull(entries["otp.bin"]);assertNull(entries["seeprom.bin"])
        assertTrue(entries[base+"account.dat"]!!.decodeToString().contains("MiiName="))
        assertTrue(!entries[base+"account.dat"]!!.decodeToString().contains("syntheticSecret"))
        assertTrue(AccountBackups.prepareExport(original,true).contentEquals(original))
    }
    @Test fun onlyAvatarForTheActualUniqueAccountIsUsed() {
        val base="mlc01/usr/save/system/act/"
        val account="80000001/account.dat"
        val correct="80000001/miiimg00.dat"
        val other="80000002/miiimg00.dat"
        val sample=archive(base+account to byteArrayOf(42),base+correct to tga(100),base+other to tga(9))
        val avatar=checkNotNull(AccountBackups.avatarFromAccountBytes(sample))
        assertEquals(driveMiiFromRaw("80000001",checkNotNull(decodeMiiRaw(tga(100)))),avatar)
        assertNull(AccountBackups.avatarFromAccountBytes(archive(base+account to byteArrayOf(1),base+other to tga(9))))
        assertNull(AccountBackups.avatarFromAccountBytes(archive(base+account to byteArrayOf(1),base+correct to tga(100),
            base+"80000002/account.dat" to byteArrayOf(1))))
        assertNull(decodeMiiRaw(tga(100).also { it[13]=2 }))
    }
}
