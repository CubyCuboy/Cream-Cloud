package com.cremacloud.testtransfer

import com.cremacloud.core.JsonCodec
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.network.HttpParseException
import com.cremacloud.network.HttpRequest
import com.cremacloud.network.NetworkHelpers
import java.io.File
import java.io.RandomAccessFile
import com.cremacloud.core.TransferSample
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow

/** A connection-scoped, bounded spool. Every ACK represents data verified on disk.
 * The original receiver/backup import is only called after verification of the full file. */
internal class ResumeUploadStore(private val clock: () -> Long = { System.nanoTime() }) {
    companion object {
        const val PATH = "/api/v1/test-files/resume"
        const val BLOCK = 256 * 1024
        const val MAX = 64 * 1024 * 1024
        private const val TTL = 15L * 60 * 1_000_000_000
        private val HEX = Regex("^[0-9a-f]{64}$")
        private val ID = Regex("^[0-9a-f]{32}$")
    }

    private data class Metadata(val address: String, val name: String, val mime: String,
                                val sender: String, val type: String, val size: Int, val sha: String)
    private data class Session(val meta: Metadata, var file: File?, var offset: Int = 0,
                               var lastOffset: Int = -1, var lastHash: String = "",
                               var updated: Long, val started:Long, val pauseCapable:Boolean, var result: String? = null, var paused:Boolean=false, var cancelled:Boolean=false, var priority:Boolean=false)
    private val sessions = LinkedHashMap<String, Session>()
    private val controls = MutableStateFlow<List<ControlledTransfer>>(emptyList())
    val controlledReceives = controls.asStateFlow()
    @Synchronized fun control(id:String,action:TransferControlAction):Boolean {
        val key=id.removePrefix("incoming-")
        if(id==key)return false
        val s=sessions[key] ?: return false
        if(s.result!=null||s.cancelled)return false
        when(action){
            TransferControlAction.PAUSE -> {if(!s.pauseCapable||s.paused)return false;s.paused=true}
            TransferControlAction.RESUME -> {if(!s.paused)return false;s.paused=false}
            TransferControlAction.CANCEL -> {s.file?.delete();s.file=null;s.cancelled=true;s.paused=false;s.priority=false}
            TransferControlAction.PRIORITIZE -> {
                if(!s.pauseCapable||s.priority||sessions.values.none{it!==s&&!it.cancelled&&it.result==null&&it.pauseCapable})return false
                sessions.values.forEach{it.priority=false};s.priority=true
            }
        }
        s.updated=clock()
        publishRecent()
        return true
    }
    private fun blocked(s:Session):Boolean=s.pauseCapable&&sessions.values.any {
        it!==s && it.priority&&!it.paused&&!it.cancelled&&it.result==null
    }
    private fun decoded(value:String)=runCatching { java.net.URLDecoder.decode(value,"UTF-8") }.getOrDefault(value)
    private fun publishControls(){
        controls.value=sessions.entries.filter{(_,s)->s.result==null&&!s.cancelled}.map{(id,s)->
            ControlledTransfer("incoming-$id",decoded(s.meta.name),decoded(s.meta.sender),"", "LAN",true,
                if(s.paused)ControlledTransferState.PAUSED else if(blocked(s))ControlledTransferState.QUEUED else ControlledTransferState.RUNNING,
                TransferSample(s.offset.toLong(),s.meta.size.toLong(),null),s.priority,
                buildSet {
                    add(TransferControlAction.CANCEL)
                    if(s.pauseCapable){
                        add(if(s.paused)TransferControlAction.RESUME else TransferControlAction.PAUSE)
                        if(!s.priority&&sessions.values.any{it!==s&&it.result==null&&!it.cancelled&&it.pauseCapable})add(TransferControlAction.PRIORITIZE)
                    }
                }, (clock()-s.started)/1_000_000,active=!blocked(s))
        }
    }
    private data class Recent(val address: String,val updated: Long,val json: com.cremacloud.core.JsonValue.Obj)
    @Volatile private var recentSnapshot: List<Recent> = emptyList()
    private fun publishRecent(){
        publishControls()
        recentSnapshot = sessions.values.filterNot{it.cancelled}.sortedByDescending { it.updated }.map { s ->
            Recent(s.meta.address,s.updated,jsonObjectOf(
                "name" to runCatching { java.net.URLDecoder.decode(s.meta.name,"UTF-8") }.getOrDefault(s.meta.name).take(160),
                "state" to if(s.result!=null)"received" else "partial","bytes" to s.offset,"total" to s.meta.size))
        }
    }

    @Synchronized
    fun clear(address: String? = null) {
        sessions.entries.removeAll { (_, s) ->
            if (address == null || s.meta.address == address) {
                s.file?.delete()
                true
            } else false
        }
        publishRecent()
    }

    fun recent(address: String):List<com.cremacloud.core.JsonValue.Obj> =
        recentSnapshot.filter { it.address==address && clock()-it.updated<=TTL }.take(6).map{it.json}

    @Synchronized
    fun accept(req: HttpRequest, address: String, spool: File,
               store: (HttpRequest) -> String): String {
        val now = clock()
        sessions.entries.removeAll { (_, s) ->
            if (now - s.updated > TTL) { s.file?.delete(); true } else false
        }
        fun header(key: String) = req.headers[key] ?: throw HttpParseException(400, "Missing resume header")
        val id = header("x-crema-resume-id")
        val offset = header("x-crema-offset").toIntOrNull() ?: -1
        val size = header("x-crema-total").toIntOrNull() ?: 0
        val sha = header("x-crema-sha256").lowercase()
        val blockHash = header("x-crema-block-sha256").lowercase()
        val meta = Metadata(address, header("x-crema-filename"), header("x-crema-mime"),
            header("x-crema-sender"), header("x-crema-device-type"), size, sha)
        if (!ID.matches(id) || !HEX.matches(sha) || !HEX.matches(blockHash) ||
            size !in 1..MAX || offset < 0 || offset >= size || offset % BLOCK != 0 ||
            req.body.size != minOf(BLOCK, size - offset) ||
            listOf(meta.name, meta.mime, meta.sender, meta.type).any { it.isBlank() || it.length > 511 })
            throw HttpParseException(400, "Invalid resume metadata")
        if (NetworkHelpers.sha256Hex(req.body) != blockHash) throw HttpParseException(422, "Invalid block SHA-256")
        var session = sessions[id]
        if (session == null) {
            if (offset != 0) throw HttpParseException(409, "Resume expired; start a new transfer")
            if (sessions.values.count { it.result == null && !it.cancelled } >= 4 || sessions.size >= 32)
                throw HttpParseException(503, "Resume queue full")
            if (!spool.isDirectory && !spool.mkdirs()) throw HttpParseException(507, "Transfer folder unavailable")
            // Import paths may require a second copy, plus temporary decompression files.
            if (spool.usableSpace < size.toLong() * 3 + 1024 * 1024)
                throw HttpParseException(507, "Insufficient space")
            val temp = File.createTempFile("resume-", ".part", spool)
            session = Session(meta,temp,updated=now,started=now,pauseCapable=req.headers["x-crema-pause-version"]=="1")
            sessions[id] = session
        } else if (session.meta != meta) {
            throw HttpParseException(403, "Resume identity mismatch")
        }
        session.updated = now
        if(session.cancelled)throw HttpParseException(403,"Reception cancelled")
        if(session.paused||blocked(session)){publishRecent();return JsonCodec.stringify(jsonObjectOf("status" to "paused"))}
        fun ack() = JsonCodec.stringify(jsonObjectOf("status" to "partial", "offset" to session.offset))
        if (offset == session.lastOffset && blockHash == session.lastHash) {
            return session.result ?: ack()
        }
        if (session.result != null || offset != session.offset) throw HttpParseException(409, "Invalid resume boundary")
        val file = requireNotNull(session.file)
        RandomAccessFile(file, "rw").use { target ->
            target.setLength(session.offset.toLong())
            target.seek(session.offset.toLong())
            target.write(req.body)
            target.fd.sync()
        }
        session.lastOffset = offset
        session.lastHash = blockHash
        session.offset += req.body.size
        publishRecent()
        if (session.offset != size) return ack()
        try {
            val payload = file.readBytes()
            if (payload.size != size || NetworkHelpers.sha256Hex(payload) != sha)
                throw HttpParseException(422, "Invalid file SHA-256")
            session.result = store(req.copy(path = "/api/v1/test-files/upload", body = payload))
            publishRecent()
            return requireNotNull(session.result)
        } catch (e: Exception) {
            sessions.remove(id)
            publishRecent()
            throw e
        } finally {
            file.delete()
            session.file = null
        }
    }
}
