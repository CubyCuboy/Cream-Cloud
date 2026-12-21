package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class MobileLanPolicyTest {
    @Test
    fun masksNetworkAddressesInStatusMessages() {
        assertEquals("Sin respuesta de IP oculta", hideLanAddresses("Sin respuesta de 192.168.1.20:8080"))
        assertEquals("Destino IP oculta", hideLanAddresses("Destino [fe80::1]:8080"))
        assertEquals("Conectado", hideLanAddresses("Conectado"))
    }

    @Test
    fun onlyMutuallyVerifiedLanEndpointCanBeProbed() {
        val entered = ClientUiState(targetAddress = "192.168.1.42:8080")
        assertNull(activeLanProbeTarget(entered))
        assertNull(activeLanProbeTarget(entered.copy(pingPassed = true, packetPassed = true)))
        assertEquals(entered.targetAddress, activeLanProbeTarget(entered.copy(mutualVerified = true)))
        assertNull(activeLanProbeTarget(entered.copy(targetAddress = "127.0.0.1:8080", mutualVerified = true)))
        assertNull(activeLanProbeTarget(entered.copy(targetAddress = " ", mutualVerified = true)))
    }
}

