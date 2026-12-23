package com.cremacloud.ui

import com.cremacloud.core.DeviceType
import com.cremacloud.core.DockProbePhase
import com.cremacloud.core.DockProbeStatus
import com.cremacloud.core.VerifiedPeer
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.async
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.yield
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class LanConnectionCoordinatorTest {
    private val peer = VerifiedPeer("192.168.1.40", "Samsung", DeviceType.ANDROID_CEMU, true, true, "first-session")
    private val measured = DockDeviceTestResult.Measured(LinkQuality.STABLE, 19)

    @Test
    fun humanDecisionSurvivesTransientLossButExplicitDisconnectIsImmediate() {
        val grace=HeartbeatGrace()
        repeat(3){assertTrue(!grace.terminal(2L,null,false))}
        assertTrue(!grace.terminal(2L,true,false))
        repeat(3){assertTrue(!grace.terminal(2L,null,false))}
        assertTrue(grace.terminal(2L,null,false))
        assertTrue(!grace.terminal(3L,null,false))
        assertTrue(grace.terminal(3L,false,true))
        assertEquals(LinkQuality.WEAK,presentLanCheck(null,null,230L).quality)
        assertEquals(LinkQuality.STABLE,presentLanCheck(null,null,12L).quality)
    }

    @Test
    fun inboundWireUpdatesDoNotChangeIdentityAndBothViewsUseTheSameResult() {
        val before = lanBranches(ClientUiState(), listOf(peer), true).single()
        val progress = peer.copy(dockProbe = DockProbeStatus(DockProbePhase.RUNNING, requestId = "p"))
        val during = lanBranches(ClientUiState(), listOf(progress), true).single()
        assertEquals(before.key, during.key)
        assertTrue(presentLanCheck(null, during.sharedProbe).running)
        val after = lanBranches(ClientUiState(), listOf(peer.copy(
            dockProbe = DockProbeStatus(DockProbePhase.STABLE, 19, requestId = "p"))), true).single()
        val state = presentLanCheck(null, after.sharedProbe)
        val snapshot = LanConnectionSnapshot(linked = listOf(after), checks = mapOf(after.key to state))
        assertEquals(before.key, after.key)
        assertEquals("Estable · 19 ms", snapshot.checks.getValue(after.key).label)
        assertEquals(measured, snapshot.dockDevices.single().lastTest)
        assertFalse(snapshot.dockDevices.single().remoteTesting)
    }

    @Test
    fun simultaneousRequestsShareOneProbeAndSurviveClosingAView() = runBlocking {
        val coordinator = LanCheckCoordinator(this)
        val started = CompletableDeferred<Unit>()
        val finish = CompletableDeferred<DockDeviceTestResult>()
        var calls = 0
        suspend fun request(): DockDeviceTestResult = coordinator.request("Samsung", null, { true }) {
            calls++
            started.complete(Unit)
            finish.await()
        }
        val map = async { request() }
        started.await()
        val notch = async { request() }
        yield()
        map.cancel()
        finish.complete(measured)
        assertEquals(measured, notch.await())
        assertEquals(1, calls)
        assertEquals(measured, coordinator.checks.value.getValue("Samsung").result)
        coordinator.retain(emptySet())
        assertTrue(coordinator.checks.value.isEmpty())
    }

    @Test
    fun terminalFailuresKeepTheirLabelAndAreNotOverwrittenByAnOlderMeasurement() {
        val oldResult = DockProbeStatus(DockProbePhase.STABLE, 19, requestId = "old")
        val local = LanCheck(result = DockDeviceTestResult.TimedOut, remoteAtStart = oldResult)
        assertEquals("Tiempo agotado", presentLanCheck(local, oldResult).label)
        val retry = DockProbeStatus(DockProbePhase.STABLE, 11, requestId = "new")
        assertEquals("Estable · 11 ms", presentLanCheck(local, retry).label)
    }
}
