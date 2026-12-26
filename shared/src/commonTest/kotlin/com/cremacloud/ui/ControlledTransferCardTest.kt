package com.cremacloud.ui

import com.cremacloud.testtransfer.ControlledTransfer
import com.cremacloud.testtransfer.ControlledTransferState
import com.cremacloud.testtransfer.TransferControlAction
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class ControlledTransferCardTest {
    private val queued=ControlledTransfer("first","save.zip","Origin","Destination","LAN",false,
        ControlledTransferState.QUEUED,available=setOf(TransferControlAction.CANCEL,TransferControlAction.PRIORITIZE))
    @Test fun onlyActualCapabilitiesAppear() {
        assertEquals(listOf(TransferControlAction.PRIORITIZE,TransferControlAction.CANCEL),visibleTransferActions(queued))
        assertEquals(listOf(TransferControlAction.RESUME),visibleTransferActions(queued.copy(
            state=ControlledTransferState.PAUSED,available=setOf(TransferControlAction.RESUME))))
        assertTrue(visibleTransferActions(queued.copy(state=ControlledTransferState.CANCELLING,available=emptySet())).isEmpty())
    }
    @Test fun legacyWorkIsHiddenOnlyForMatchingActiveDirectionAndTransport() {
        assertFalse(controlledMatchesLegacy(listOf(queued),"save.zip",false,"LAN"))
        val active=queued.copy(id="second",active=true,state=ControlledTransferState.RUNNING)
        assertTrue(controlledMatchesLegacy(listOf(queued,active),"save.zip",false,"LAN"))
        assertFalse(controlledMatchesLegacy(listOf(queued,active),"save.zip",true,"LAN"))
        assertFalse(controlledMatchesLegacy(listOf(queued,active),"save.zip",false,"USB"))
        assertFalse(controlledMatchesLegacy(listOf(queued,active),"other.zip",false,"LAN"))
        assertTrue(controlledMatchesLegacy(listOf(queued,active),"save.zip",false,"lan"))
    }
}
