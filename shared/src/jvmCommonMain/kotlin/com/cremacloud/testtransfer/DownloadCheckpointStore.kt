package com.cremacloud.testtransfer

/**
 * Keep only one interrupted download in the current process. Never write a
 * partial file into the user's storage. The exact peer route and complete
 * offer identity are required to continue; whole-file SHA verification is
 * still mandatory before any import/acknowledgement.
 */
internal class DownloadCheckpointStore(private val clock:()->Long = System::nanoTime) {
    private data class Key(val peer:String,val id:String,val name:String,val mime:String,val size:Int,val sha:String)
    internal data class Partial(val bytes:ByteArray,val offset:Int)
    private data class Entry(val key:Key,val partial:Partial,val at:Long)
    private var held:Entry?=null
    private val limitNanos=30L*60*1_000_000_000
    private fun key(peer:String,item:OutboxFileSummary):Key? {
        if(item.sizeBytes !in 1..ResumeUploadStore.MAX ||
           !item.id.matches(Regex("[a-zA-Z0-9_-]{1,96}")) ||
           !item.sha256.matches(Regex("[a-fA-F0-9]{64}")))return null
        return Key(peer,item.id,item.filename,item.mimeType,item.sizeBytes,item.sha256.lowercase())
    }
    private fun current():Entry? {
        if(held?.let { clock()-it.at !in 0L..limitNanos }==true)held=null
        return held
    }
    @Synchronized fun remember(peer:String,item:OutboxFileSummary,bytes:ByteArray,offset:Int){
        val exact=key(peer,item)?:return
        if(bytes.size!=exact.size || offset !in 1 until bytes.size || offset%ResumeUploadStore.BLOCK!=0)return
        held=Entry(exact,Partial(bytes,offset),clock())
    }
    @Synchronized fun progress(peer:String,item:OutboxFileSummary):Int =
        current()?.takeIf { it.key==key(peer,item) }?.partial?.offset?:0

    // A different download evicts the old buffer, keeping memory bounded.
    @Synchronized fun take(peer:String,item:OutboxFileSummary):Partial? {
        val entry=current()
        held=null
        return entry?.takeIf { it.key==key(peer,item) }?.partial
    }
    @Synchronized fun discard(peer:String,item:OutboxFileSummary) {
        if(current()?.key==key(peer,item))held=null
    }
    @Synchronized fun reconcile(peer:String,offers:List<OutboxFileSummary>) {
        val entry=current()?:return
        if(entry.key.peer==peer && offers.none { key(peer,it)==entry.key })held=null
    }
}
