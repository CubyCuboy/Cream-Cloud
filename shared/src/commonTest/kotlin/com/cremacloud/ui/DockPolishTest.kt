package com.cremacloud.ui

import com.cremacloud.core.DeviceType
import com.cremacloud.core.VerifiedPeer
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class DockPolishTest {
    @Test
    fun bulkCloseSelectsOnlyTheRequestedTransport() {
        val lan = VerifiedPeer("192.168.1.20", "PC", DeviceType.WINDOWS_CEMU, true, true, "lan")
        val usbA = VerifiedPeer("127.0.0.1", "A", DeviceType.ANDROID_CEMU, true, true, "usb1")
        val usbB = VerifiedPeer("::1", "B", DeviceType.ANDROID_TABLET, true, true, "usb2")
        val client = ClientUiState(targetAddress = "192.168.1.21:8765", mutualVerified = true,
            verifiedServerLabel = "Otro PC", remoteDeviceType = DeviceType.WINDOWS_CEMU)
        val peers = listOf(lan, usbA, usbB, lan.copy(peerIp = "192.168.1.55", packetVerified = false))
        assertEquals(DockClosurePlan(client.targetAddress, listOf(lan)), planDockClosure(client, peers, usb = false))
        assertEquals(DockClosurePlan(null, listOf(usbA, usbB)), planDockClosure(client, peers, usb = true))
        assertEquals(DockClosurePlan(null, listOf(usbB)), planDockClosure(client, peers, usb = true, onlyAddress = usbB.peerIp))
        assertNull(planDockClosure(client, peers, usb = false, onlyAddress = usbB.peerIp).outgoing)
    }

    @Test
    fun headerReservesSpaceForTransfersAndOnlyExpandsGroupsThatFit() {
        assertEquals(listOf(false), notchNamedGroups(124, listOf(1), 0))
        assertEquals(listOf(true), notchNamedGroups(210, listOf(1), 0))
        assertEquals(listOf(false), notchNamedGroups(210, listOf(1), 2))
        assertEquals(listOf(false, true), notchNamedGroups(460, listOf(3, 1), 1))
        assertEquals(listOf(true, true, true), notchNamedGroups(620, listOf(1, 1, 1), 2))
        assertEquals(listOf(true, true), notchNamedGroups(650, listOf(3, 1), 0))
    }
}
