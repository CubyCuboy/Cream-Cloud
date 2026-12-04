package com.cremacloud.core

import com.cremacloud.ui.ClientUiState
import com.cremacloud.ui.forLan
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull

class LanConnectionStateTest {
    @Test
    fun usbConnectionDoesNotAppearAsATestedLanConnection() {
        val usb = ClientUiState(
            targetAddress = "http://127.0.0.1:8765",
            statusBanner = "Destino configurado para cable USB",
            pingPassed = true,
            packetPassed = true,
            mutualVerified = true
        )
        val lan = usb.forLan()
        assertEquals("", lan.targetAddress)
        assertNull(lan.statusBanner)
        assertFalse(lan.canTransferFiles)
        assertFalse(lan.isConnectionVerified)
        assertEquals("http://127.0.0.1:8765", usb.targetAddress)
    }

    @Test
    fun lanConnectionKeepsItsResults() {
        val lan = ClientUiState(
            targetAddress = "192.168.1.20:8765",
            statusBanner = "Prueba superada",
            pingPassed = true,
            packetPassed = true,
            mutualVerified = true
        )
        assertEquals(lan, lan.forLan())
    }
}
