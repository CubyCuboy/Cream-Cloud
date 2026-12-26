package com.cremacloud.testtransfer

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class WiiUVideoConversionTest {
    @Test fun scalesWithoutUpscalingAndKeepsOrientation() {
        assertEquals(WiiUVideoDimensions(1280,720),wiiUVideoDimensions(3840,2160))
        assertEquals(WiiUVideoDimensions(720,1280),wiiUVideoDimensions(2160,3840))
        assertEquals(WiiUVideoDimensions(640,360),wiiUVideoDimensions(640,360))
        val dimensions = wiiUVideoDimensions(2049,1301)
        assertTrue(dimensions.width <= 1280 && dimensions.height <= 720)
        assertEquals(0,dimensions.width % 2)
        assertEquals(0,dimensions.height % 2)
    }
    @Test fun onlyOffersVideoAndNamesANewCopy() {
        assertTrue(isConvertibleVideo(PickedTestFile("clip.mkv","application/octet-stream", byteArrayOf())))
        assertTrue(isConvertibleVideo(PickedTestFile("clip","video/mp4", byteArrayOf())))
        assertFalse(isConvertibleVideo(PickedTestFile("save.zip","application/zip", byteArrayOf())))
        assertFalse(isConvertibleVideo(PickedTestFile("photo.png","image/png", byteArrayOf())))
        assertEquals("clip - Wii U.mp4",compatibleVideoFilename("clip.mkv"))
        assertEquals("a_b_c - Wii U.mp4",compatibleVideoFilename("a/b:c.MOV"))
    }
}
