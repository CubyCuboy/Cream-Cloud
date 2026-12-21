package com.cremacloud.ui

import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.VerifiedPeer
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.runBlocking
import kotlin.test.*

class LanTopologyTest {
    private fun branch(key: String, endpoint: String? = "192.168.1.10:8080") =
        LanBranch(key, key, DeviceType.WINDOWS_CEMU, endpoint)

    @Test
    fun immediateRepliesKeepBranchVisibleForFifteenHundredMillis() = runBlocking {
        val waits = mutableListOf<Long>()
        val trips = mutableListOf<LinkTrip>()
        val outcomes = mutableListOf<LinkQuality>()
        testLanBranches(listOf(branch("one")), { true }, { LanProbeResult.Measured(1) },
            { _, trip -> trips += trip },
            { _, quality -> outcomes += quality },
            wait = { waits += it })
        assertEquals(1500L, waits.sum())
        assertEquals(List(3) { listOf(LinkTrip.OUTBOUND, LinkTrip.RETURNING) }.flatten(), trips)
        assertEquals(listOf(LinkQuality.STABLE), outcomes)
    }

    @Test
    fun cancellationDuringVisualPauseNeverSendsProbe() = runBlocking {
        var calls = 0
        assertFailsWith<CancellationException> {
            testLanBranches(listOf(branch("one")), { true },
                { calls++; LanProbeResult.Measured(1) },
                { _, _ -> }, { _, _ -> fail("Cancelled branch published a result") },
                wait = { throw CancellationException("cancel during animation") })
        }
        assertEquals(0, calls)
    }

    @Test
    fun classifyStableIntermittentFailureAndMissingData() {
        fun measured(vararg ms: Long) = ms.map { LanProbeResult.Measured(it) }
        assertEquals(LinkQuality.STABLE, classifyLan(measured(8, 27, 12)))
        assertEquals(LinkQuality.WEAK, classifyLan(measured(10, 122, 30)))
        assertEquals(LinkQuality.WEAK, classifyLan(measured(15, 11) + LanProbeResult.NoResponse))
        assertEquals(LinkQuality.FAILED, classifyLan(List(3) { LanProbeResult.NoResponse }))
        assertEquals(LinkQuality.UNKNOWN, classifyLan(measured(3) + LanProbeResult.Unavailable))
    }

    @Test
    fun probesOnlyEligibleEndpointsInOrderAndReturnsOnlyForReplies() = runBlocking {
        val one = branch("one")
        val two = branch("two", "192.168.1.11:8080")
        val unknown = branch("incoming", null)
        val usb = branch("usb", "127.0.0.1:8080")
        val calls = mutableListOf<String>()
        val events = mutableListOf<String>()
        testLanBranches(listOf(one, unknown, usb, two), { true }, { endpoint ->
            calls += endpoint
            if (endpoint == one.endpoint) LanProbeResult.Measured(20) else LanProbeResult.NoResponse
        }, { key, phase -> events += "$key:$phase" }, { key, result -> events += "$key:$result" })
        assertEquals(List(3) { one.endpoint } + List(3) { two.endpoint }, calls)
        assertEquals(List(3) { listOf("one:OUTBOUND", "one:RETURNING") }.flatten() +
            listOf("one:STABLE", "incoming:UNKNOWN", "usb:UNKNOWN") +
            List(3) { "two:OUTBOUND" } + "two:FAILED", events)
    }

    @Test
    fun disconnectAndCancellationDoNotPublishStaleMeasurements() = runBlocking {
        val item = branch("one")
        var active = true
        val states = mutableListOf<LinkQuality>()
        testLanBranches(listOf(item), { active }, {
            active = false
            LanProbeResult.Measured(8)
        }, { _, _ -> }, { _, quality -> states += quality })
        assertEquals(listOf(LinkQuality.UNKNOWN), states)
        states.clear()
        assertFailsWith<CancellationException> {
            testLanBranches(listOf(item, branch("later")), { true },
                { throw CancellationException("fixture cancel") }, { _, _ -> }, { _, q -> states += q })
        }
        assertTrue(states.isEmpty())
    }

    @Test
    fun detectedUnverifiedAndUsbDevicesCannotBecomeLanBranches() {
        fun peer(ip: String, verified: Boolean) =
            VerifiedPeer(ip, "PC", DeviceType.WINDOWS_CEMU, true, verified, "fixture")
        val state = ClientUiState(targetAddress = "192.168.1.10:8080")
        val peers = listOf(peer("192.168.1.10", true), peer("192.168.1.11", false), peer("127.0.0.1", true))
        val connected = lanBranches(state, peers, true)
        assertEquals(1, connected.size)
        assertNull(connected.single().endpoint)
        assertEquals("192.168.1.10", connected.single().probeTarget)
        val ready = state.copy(mutualVerified = true, verifiedServerLabel = "PC", remoteDeviceType = DeviceType.WINDOWS_CEMU)
        assertEquals(1, lanBranches(ready, peers, true).size)
        assertEquals(state.targetAddress, lanBranches(ready, peers, true).single().endpoint)
        assertTrue(lanBranches(state, peers, false).isEmpty())
    }

    @Test
    fun incomingPeerMustAdvertiseOneMatchingListener() {
        val peer = VerifiedPeer("192.168.1.10", "Samsung", DeviceType.ANDROID_CEMU, true, true, "fixture")
        val matching = DiscoveredServer("Samsung", peer.peerDeviceType, peer.peerIp, 8081, 1)
        assertEquals(matching, confirmedLanListener(peer, listOf(matching, matching)))
        assertNull(confirmedLanListener(peer, listOf(matching.copy(host = "192.168.1.20"))))
        assertNull(confirmedLanListener(peer, listOf(matching.copy(deviceName = "Otro equipo"))))
        assertNull(confirmedLanListener(peer, listOf(matching, matching.copy(port = 8090))))
        assertNull(confirmedLanListener(peer, emptyList()))
    }
}

