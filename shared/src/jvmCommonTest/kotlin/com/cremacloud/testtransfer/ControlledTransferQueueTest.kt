package com.cremacloud.testtransfer

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.async
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withTimeout
import kotlin.test.*

class ControlledTransferQueueTest {
    @Test fun priorityAndPauseControlActualExecution()=runBlocking {
        withTimeout(5000) {
            val q=ControlledTransferQueue()
            val gate=CompletableDeferred<Unit>()
            val begin=CompletableDeferred<Unit>()
            val checked=CompletableDeferred<Unit>()
            val sequence=mutableListOf<String>()
            val first=async(start=CoroutineStart.UNDISPATCHED){
                q.execute("first","A","B","LAN",false,100){
                    it.capabilities(true,true);sequence+="first";begin.complete(Unit)
                    gate.await();it.checkpoint();checked.complete(Unit)
                }
            }
            begin.await()
            val second=async(start=CoroutineStart.UNDISPATCHED){q.execute("second","A","B","LAN",false,100){sequence+="second"}}
            val third=async(start=CoroutineStart.UNDISPATCHED){q.execute("third","A","B","LAN",true,100){sequence+="third"}}
            val firstId=q.rows.value.first{it.name=="first"}.id
            val secondId=q.rows.value.first{it.name=="second"}.id
            val thirdId=q.rows.value.first{it.name=="third"}.id
            assertTrue(q.control(thirdId,TransferControlAction.PRIORITIZE))
            assertTrue(q.control(firstId,TransferControlAction.PAUSE))
            assertEquals(ControlledTransferState.PAUSING,q.rows.value.first{it.id==firstId}.state)
            gate.complete(Unit)
            q.rows.first{rows->rows.any{it.id==firstId&&it.state==ControlledTransferState.PAUSED}}
            assertFalse(checked.isCompleted)
            assertEquals(listOf("first"),sequence)
            assertTrue(q.control(secondId,TransferControlAction.PAUSE))
            assertTrue(q.control(firstId,TransferControlAction.RESUME))
            first.await();third.await()
            assertEquals(listOf("first","third"),sequence)
            assertTrue(q.control(secondId,TransferControlAction.RESUME))
            second.await()
            assertEquals(listOf("first","third","second"),sequence)
            assertTrue(q.rows.value.isEmpty())
        }
    }
    @Test fun cancelledQueuedWorkNeverStartsAndLegacyCannotPause()=runBlocking {
        withTimeout(5000){
            val q=ControlledTransferQueue()
            val gate=CompletableDeferred<Unit>()
            val first=async(start=CoroutineStart.UNDISPATCHED){q.execute("legacy","A","B","LAN",false,1){it.capabilities(false,true);gate.await();it.checkpoint()}}
            val second=async(start=CoroutineStart.UNDISPATCHED){q.execute("pending","A","B","LAN",true,1){error("Cancelled transfer must not execute")}}
            val firstId=q.rows.value.first{it.name=="legacy"}.id
            val secondId=q.rows.value.first{it.name=="pending"}.id
            assertFalse(q.control(firstId,TransferControlAction.PAUSE))
            assertTrue(q.control(secondId,TransferControlAction.CANCEL))
            assertFailsWith<TransferCancelled>{second.await()}
            assertTrue(q.control(firstId,TransferControlAction.CANCEL))
            gate.complete(Unit)
            assertFailsWith<TransferCancelled>{first.await()}
            assertTrue(q.rows.value.isEmpty())
        }
    }

    @Test fun voluntaryCloseRetiresOnlyThatPeersQueuedAndActiveWork()=runBlocking {
        withTimeout(5000) {
            val q=ControlledTransferQueue()
            val gate=CompletableDeferred<Unit>()
            val active=async(start=CoroutineStart.UNDISPATCHED) {
                q.execute("active","A","B","LAN",false,1,peerRoute="192.0.2.1"){ execution ->
                    execution.capabilities(false,false)
                    gate.await();execution.checkpoint()
                }
            }
            val queued=async(start=CoroutineStart.UNDISPATCHED) {
                q.execute("queued","A","B","LAN",false,1,peerRoute="192.0.2.1"){ error("Retired queue must never start") }
            }
            val unaffected=async(start=CoroutineStart.UNDISPATCHED) {
                q.execute("other","A","C","LAN",false,1,peerRoute="192.0.2.2"){ "done" }
            }
            q.retirePeer("192.0.2.1")
            assertFailsWith<TransferCancelled>{queued.await()}
            gate.complete(Unit)
            assertFailsWith<TransferCancelled>{active.await()}
            assertEquals("done",unaffected.await())
            assertTrue(q.rows.value.isEmpty())
        }
    }
}
