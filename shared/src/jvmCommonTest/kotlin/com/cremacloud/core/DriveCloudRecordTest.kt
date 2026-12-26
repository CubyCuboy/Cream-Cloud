package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

internal class DriveCloudRecordTest {
    private fun folder() = DriveFile("slot","Slot 1",DRIVE_FOLDER_MIME,true,true,true,true,
        driveCreatedAt="2026-12-21T02:00:00Z")

    @Test fun acceptsNativeWiiURecordAndPreservesOrigin() {
        val fromWiiU = """
            {"schema":1,"details":{"kind":"save","uploadedFrom":"Wii U","uploadedAt":"2026-12-04T15:03:00Z","updatedAt":"2026-12-11T16:10:00Z","updatedFrom":"Wii U","sizeBytes":"2048"}}
        """.trimIndent().encodeToByteArray()
        val record = checkNotNull(DriveCloudRecord.decode(fromWiiU))
        val file = folder().withCloudRecord(record)
        assertTrue(file.isSaveFolder)
        assertEquals("Wii U",file.uploadedFrom)
        assertEquals(2048L,file.sizeBytes)
        assertEquals("2026-12-04T15:03:00Z",file.uploadedAt)
        val updated = file.cloudRecord().copy(updatedFrom="PC",updatedAt="2026-12-22T08:03:00Z",sizeBytes=4096)
        val rendered = DriveCloudRecord.decode(DriveCloudRecord.encode(updated.properties()))
        assertEquals(updated,rendered)
        assertEquals("Wii U",rendered?.uploadedFrom)
        assertEquals("PC",rendered?.updatedFrom)
    }

    @Test fun strictlyParsesAndPrefersNewerRevisionWithoutReplacingOriginal() {
        val props=DriveCloudRecord(kind="save",uploadedFrom="Wii U",uploadedAt="2026-12-04T15:03:00Z",
            updatedFrom="PC",updatedAt="2026-12-22T01:00:01Z",sizeBytes=200)
        val marker=DriveCloudRecord(kind="save",uploadedFrom="Other",uploadedAt="2026-12-07T15:03:00Z",
            updatedFrom="Android",updatedAt="2026-12-22T01:00:01.1Z",sizeBytes=300)
        val merged=props.withFallback(marker)
        assertEquals("Wii U",merged.uploadedFrom)
        assertEquals("Android",merged.updatedFrom)
        assertEquals(300L,merged.sizeBytes)
        assertEquals("PC",props.withFallback(marker.copy(updatedAt="2026-12-22T01:00:00Z")).updatedFrom)
    }

    @Test fun refusesMalformedOrFutureSchemaAndDoesNotInventUnknownDetails() {
        assertNull(DriveCloudRecord.decode("""{"schema":2,"details":{"uploadedFrom":"Wii U"}}""".encodeToByteArray()))
        assertNull(DriveCloudRecord.decode(ByteArray(DRIVE_RECORD_LIMIT+1)))
        assertNull(DriveCloudRecord.decode("""{"schema":1,"details":[[[[[[[[]]]]]]]]}""".encodeToByteArray()))
        val bad=checkNotNull(DriveCloudRecord.decode("""{"schema":1,"details":{"sizeBytes":"-5","uploadedAt":"no-date","uploadedFrom":"bad\u0000value","kind":"exe"}}""".encodeToByteArray()))
        assertNull(bad.sizeBytes)
        assertNull(bad.uploadedAt)
        assertNull(bad.uploadedFrom)
        assertNull(bad.kind)
        assertTrue(reservedDriveRecord(".creamcloud-meta-v1.txt"))
        assertTrue(reservedDriveRecord(".CREAMCLOUD-META-V1.TXT"))
    }
}
