package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull

class DockDeviceTest {
    @Test
    fun capacityReservesRoomForOverflow() {
        assertEquals(0, dockDeviceCapacity(150, 3))
        assertEquals(1, dockDeviceCapacity(320, 3))
        assertEquals(2, dockDeviceCapacity(430, 3))
        assertEquals(3, dockDeviceCapacity(500, 3))
        assertEquals(0, dockDeviceCapacity(500, 0))
        assertEquals(1, dockDeviceCapacity(160, 1))
    }

    @Test
    fun usbNeverReportsSignalAndLanHasHonestFallback() {
        val usb = DockDevice("fixture-usb", "Consola", usb = true, active = true)
        val lan = DockDevice("fixture-lan", "Consola de prueba", usb = false, active = false)
        assertEquals("USB", usb.transport)
        assertEquals("LAN", lan.transport)
        assertNull(usb.signalLabel)
        assertNull(lan.signalLabel)
        assertFalse(lan.active)
    }

    @Test
    fun wifiExampleIsDistinctAndShowsItsSuppliedIntensity() {
        val wifi = DockDevice("fixture-wifi", "Tablet", usb = false, active = false, wifi = true, signalBars = 3)
        assertEquals("Wi-Fi", wifi.transport)
        assertEquals("3/4", wifi.signalLabel)
        assertNull(wifi.copy(signalBars = null).signalLabel)
    }

    @Test
    fun dockProbeKeepsUnavailableDistinctFromFailureAndUsesRealLatency() {
        assertEquals(DockDeviceTestResult.Unavailable, dockDeviceTestResult(listOf(LanProbeResult.Unavailable)))
        assertEquals(DockDeviceTestResult.NoResponse, dockDeviceTestResult(listOf(LanProbeResult.NoResponse)))
        assertEquals(DockDeviceTestResult.Measured(LinkQuality.STABLE, 17L),
            dockDeviceTestResult(listOf(LanProbeResult.Measured(12), LanProbeResult.Measured(22), LanProbeResult.Measured(17))))
    }
}

