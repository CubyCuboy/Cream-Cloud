package com.cremacloud.core
import kotlinx.coroutines.runBlocking
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue
import kotlin.test.assertFalse

class DriveFolderSizeTest {
    @Test fun recursivePaginatedDeduplicated() = runBlocking {
        val result=scanDriveFolderSize("root") { folder,page ->
            when(folder to page) {
                "root" to null -> DriveSizePage(listOf(DriveSizeEntry("a",true,null),DriveSizeEntry("b",false,1200)),"next")
                "root" to "next" -> DriveSizePage(listOf(DriveSizeEntry("c",false,2000)),null)
                "a" to null -> DriveSizePage(listOf(DriveSizeEntry("b",false,1200),DriveSizeEntry("d",false,300)),null)
                else -> error("unexpected")
            }
        }
        assertEquals(3500,result.bytes);assertTrue(result.complete)
        assertEquals("3.5 KB",formatDriveBytes(result.bytes))
    }
    @Test fun partialAndLoop()=runBlocking {
        val result=scanDriveFolderSize("root"){ _,_ ->
            DriveSizePage(listOf(DriveSizeEntry("unknown",false,null),DriveSizeEntry("known",false,5)),"same")
        }
        assertEquals(5,result.bytes);assertFalse(result.complete)
    }
    @Test fun regionOffsetsRespectDaylightSavings() {
        assertTrue(formatDriveTimeInZone("2026-01-01T12:00:00Z","America/Santiago").endsWith("09:00"))
        assertTrue(formatDriveTimeInZone("2026-07-01T12:00:00Z","America/Santiago").endsWith("08:00"))
    }
}
