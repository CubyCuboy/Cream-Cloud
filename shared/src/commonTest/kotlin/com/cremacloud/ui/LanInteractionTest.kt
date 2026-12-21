package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

class LanInteractionTest {
    @Test
    fun acceptsLanIpv4AndOptionalPort() {
        assertEquals("192.168.1.20", lanManualIpv4(" 192.168.1.20 "))
        assertEquals("192.168.1.20:8080", lanManualIpv4("192.168.1.20:8080"))
        listOf("", "256.2.3.4", "1.2.3", "1.2.3.4/", "1.2.3.4:0", "1.2.3.4:65536",
            "1.2.3.4:80:4321", "example.com").forEach { assertNull(lanManualIpv4(it), it) }
    }

    @Test
    fun notchDragExpandsDownOrCollapsesUpAndIgnoresSmallDrags() {
        assertTrue(notchDragDestination(false, 20f))
        assertFalse(notchDragDestination(true, -20f))
        assertFalse(notchDragDestination(false, 8f))
        assertTrue(notchDragDestination(true, -8f))
    }
}
