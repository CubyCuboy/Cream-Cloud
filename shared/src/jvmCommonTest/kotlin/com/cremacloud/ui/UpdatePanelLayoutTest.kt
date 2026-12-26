package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertFalse
import kotlin.test.assertTrue
import kotlin.test.assertEquals

class UpdatePanelLayoutTest {
    @Test fun reflowsForPhoneAndLargeText() {
        assertFalse(wideUpdater(360f,1f))
        assertFalse(wideUpdater(740f,1f))
        assertTrue(wideUpdater(1100f,1f))
        assertFalse(wideUpdater(1100f,1.75f))
        assertTrue(wideUpdater(1100f,1.4f))
    }

    @Test fun receivingAllBytesIsNotSuccessfulVerification() {
        assertEquals("p2_review",updatePanelLayoutStep(false,false,0,100))
        assertEquals("p2_download",updatePanelLayoutStep(false,true,30,100))
        assertEquals("upd3_verifying",updatePanelLayoutStep(false,true,100,100))
        assertEquals("p2_verified",updatePanelLayoutStep(true,false,100,100))
        assertEquals("p2_review",updatePanelLayoutStep(false,false,100,100))
    }

    @Test fun packageSizeNeverReportsZeroMegabytesForSmallPackages() {
        assertEquals("700 B", readableUpdateSize(700))
        assertEquals("1.5 KiB", readableUpdateSize(1536))
        assertEquals("1 MiB", readableUpdateSize(1048576))
    }
}
