package com.cremacloud.ui

import com.cremacloud.core.DeviceType
import com.cremacloud.core.DockProbePhase
import com.cremacloud.core.DockProbeStatus
import com.cremacloud.core.VerifiedPeer
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class UsbDockStateTest {
    @Test
    fun pcShowsOneSamsungAndNeverItsOwnLoopback() {
        val incoming = VerifiedPeer("127.0.0.1", "Samsung", DeviceType.ANDROID_CEMU, true, true, "test",
            DockProbeStatus(DockProbePhase.STABLE, 20))
        val self = incoming.copy(peerIp = "::1", peerName = "PC", peerDeviceType = DeviceType.WINDOWS_CEMU)
        val active = ClientUiState(targetAddress = "127.0.0.1:18765", remoteDeviceType = DeviceType.ANDROID_CEMU,
            remoteDeviceName = "Samsung", mutualVerified = true)
        val rows = workspaceDockDevices(DeviceType.WINDOWS_CEMU, setOf("PC"), active, listOf(incoming, self), true, null)
        assertEquals(listOf("Samsung"), rows.map { it.name })
        assertEquals(DockDeviceTestResult.Measured(LinkQuality.STABLE, 20), rows.single().lastTest)
        assertTrue(workspaceDockDevices(DeviceType.WINDOWS_CEMU, setOf("PC"), active,
            listOf(incoming, self), false, null).isEmpty())
    }
    @Test
    fun timedOutOrDisconnectedSessionsCannotBeOverwrittenByLateReplies() {
        val running = DockProbeStatus(DockProbePhase.RUNNING, measureHere = true, requestId = "1")
        val timeout = DockProbeStatus(DockProbePhase.TIMED_OUT, requestId = "1")
        val late = DockProbeStatus(DockProbePhase.STABLE, 12, requestId = "1")
        val retry = running.copy(requestId = "2")
        assertTrue(com.cremacloud.core.acceptsDockProbe(running, timeout))
        assertTrue(!com.cremacloud.core.acceptsDockProbe(timeout, late))
        assertTrue(com.cremacloud.core.acceptsDockProbe(timeout, retry))
        assertTrue(!com.cremacloud.core.acceptsDockProbe(retry, late))
        assertTrue(!com.cremacloud.core.acceptsDockProbe(null, late))
        assertTrue(!com.cremacloud.core.acceptsDockProbe(retry, running.copy(requestId = null)))
    }
}
