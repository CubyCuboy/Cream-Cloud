package com.cremacloud.testtransfer

import com.cremacloud.core.TransferSample
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.update
import kotlin.time.TimeSource

enum class TransferControlAction { PAUSE, RESUME, CANCEL, PRIORITIZE }
enum class ControlledTransferState { QUEUED, RUNNING, PAUSING, PAUSED, RECONNECTING, CANCELLING }

data class ControlledTransfer(
    val id: String, val name: String, val origin: String, val destination: String,
    val link: String, val download: Boolean, val state: ControlledTransferState,
    val sample: TransferSample? = null, val priority: Boolean = false,
    val available: Set<TransferControlAction> = emptySet(), val elapsedMillis: Long? = null,
    val active: Boolean = false, val sourceId:String? = null, val peerRoute:String? = null
)

class TransferCancelled : CancellationException("Transfer cancelled")

/** The transport reports capabilities only once it knows the protocol.
 * Checkpoints are reached between independently verified blocks. */
interface TransferExecution {
    fun capabilities(pause: Boolean, cancel: Boolean)
    suspend fun checkpoint()
    fun report(sample: TransferSample)
}

internal class ControlledTransferQueue {
    private val items = MutableStateFlow<List<ControlledTransfer>>(emptyList())
    val rows: StateFlow<List<ControlledTransfer>> = items.asStateFlow()
    private val counter = MutableStateFlow(0L)

    private fun id(): String {
        while (true) {
            val old = counter.value
            if (counter.compareAndSet(old, old + 1)) return "local-${old + 1}"
        }
    }
    private val queuedActions = setOf(TransferControlAction.PAUSE, TransferControlAction.CANCEL, TransferControlAction.PRIORITIZE)
    private fun mutate(id:String, block:(ControlledTransfer)->ControlledTransfer) {
        items.update { list -> list.map { if (it.id == id) block(it) else it } }
    }
    fun control(id: String, action: TransferControlAction): Boolean {
        while (true) {
            val old = items.value
            val row = old.firstOrNull { it.id == id } ?: return false
            if (action !in row.available) return false
            val next = when (action) {
                TransferControlAction.PRIORITIZE -> row.copy(priority=true, available=row.available-action)
                TransferControlAction.PAUSE -> row.copy(state=if(row.active) ControlledTransferState.PAUSING else ControlledTransferState.PAUSED,
                    available=(row.available-action)+TransferControlAction.RESUME)
                TransferControlAction.RESUME -> row.copy(state=if(row.active) ControlledTransferState.RUNNING else ControlledTransferState.QUEUED,
                    available=(row.available-action)+TransferControlAction.PAUSE)
                TransferControlAction.CANCEL -> row.copy(state=ControlledTransferState.CANCELLING,available=emptySet())
            }
            if (items.compareAndSet(old,old.map { if(it.id==id)next else it })) return true
        }
    }
    /** A retired link invalidates its queued and active work, including paused
     * jobs. This is not a retryable network error and cannot be resumed later. */
    fun retirePeer(peerRoute:String) {
        if(peerRoute.isBlank())return
        items.update { rows -> rows.map { row ->
            if(row.peerRoute==peerRoute)row.copy(state=ControlledTransferState.CANCELLING,available=emptySet()) else row
        } }
    }
    suspend fun <T> execute(name:String,origin:String,destination:String,link:String,download:Boolean,total:Long?,sourceId:String?=null,
                            peerRoute:String?=null, task:suspend (TransferExecution)->T):T {
        val id=id()
        val row=ControlledTransfer(id,name,origin,destination,link,download,ControlledTransferState.QUEUED,
            TransferSample(0,total,null),available=queuedActions,sourceId=sourceId,peerRoute=peerRoute)
        items.update { it+row }
        try {
            while(true){
                val list=items.first { rows ->
                    val own=rows.firstOrNull { it.id==id }
                    own==null||own.state==ControlledTransferState.CANCELLING||
                    (rows.none { it.active } &&
                     rows.filter { it.state==ControlledTransferState.QUEUED }.sortedByDescending { it.priority }.firstOrNull()?.id==id)
                }
                val own=list.firstOrNull { it.id==id } ?: throw TransferCancelled()
                if(own.state==ControlledTransferState.CANCELLING)throw TransferCancelled()
                if(items.compareAndSet(list,list.map { if(it.id==id)it.copy(active=true,state=ControlledTransferState.RUNNING,available=emptySet()) else it }))break
            }
            val start=TimeSource.Monotonic.markNow()
            val execution=object:TransferExecution {
                override fun capabilities(pause:Boolean,cancel:Boolean) {
                    mutate(id){r->
                        if(r.state==ControlledTransferState.CANCELLING)r else r.copy(available=buildSet {
                            if(cancel)add(TransferControlAction.CANCEL)
                            if(pause)add(if(r.state==ControlledTransferState.PAUSED||r.state==ControlledTransferState.PAUSING)TransferControlAction.RESUME else TransferControlAction.PAUSE)
                        })
                    }
                }
                override suspend fun checkpoint() {
                    mutate(id){r->if(r.state==ControlledTransferState.PAUSING)r.copy(state=ControlledTransferState.PAUSED) else r}
                    val r=items.first { rows -> rows.firstOrNull{it.id==id}?.state !in setOf(ControlledTransferState.PAUSED,ControlledTransferState.PAUSING) }.firstOrNull{it.id==id}
                    if(r==null||r.state==ControlledTransferState.CANCELLING)throw TransferCancelled()
                }
                override fun report(sample:TransferSample) {
                    mutate(id){r->r.copy(sample=sample,elapsedMillis=start.elapsedNow().inWholeMilliseconds,
                        state=if(r.state in setOf(ControlledTransferState.PAUSING,ControlledTransferState.PAUSED,ControlledTransferState.CANCELLING))r.state
                        else if(sample.reconnecting)ControlledTransferState.RECONNECTING else ControlledTransferState.RUNNING)}
                }
            }
            return task(execution)
        } finally { items.update { rows->rows.filterNot { it.id==id } } }
    }
}
