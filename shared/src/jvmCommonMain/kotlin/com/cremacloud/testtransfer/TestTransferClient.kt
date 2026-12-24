package com.cremacloud.testtransfer

import com.cremacloud.core.tr

import com.cremacloud.core.AccountBackups
import com.cremacloud.core.JsonCodec
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.JsonValue
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.network.NetworkHelpers
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlin.coroutines.coroutineContext
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URI
import java.net.URLEncoder
import java.nio.charset.StandardCharsets
import java.util.UUID

// MÓDULO ACTIVO DE PRUEBA: implementación temporal del intercambio de archivos/imágenes.

private class RemoteStorageError(override val receiptKey:String,override val declined:Boolean,detail:String):
    IOException(detail),RemoteStorageOutcome

class HttpTestTransferClient(
    private val connectTimeoutMs: Int = 5000,
    private val readTimeoutMs: Int = 20000
) : TestTransferClientBridge {

    private val partialDownloads=DownloadCheckpointStore()

    override suspend fun uploadFile(
        baseUrl: String,
        senderName: String,
        senderDeviceType: String,
        file: PickedTestFile,
        execution: TransferExecution?,
        onProgress: (com.cremacloud.core.TransferSample) -> Unit
    ): TransferredFileRecord = withContext(Dispatchers.IO) {
        val sentAt=NetworkHelpers.currentIsoUtc()
        val startNanos=System.nanoTime()
        val payload = LanSaveTree.forTransfer(file)
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val sha256 = NetworkHelpers.sha256Hex(payload.bytes)
        val encodedName = URLEncoder.encode(payload.filename, StandardCharsets.UTF_8.name())
        val encodedSender = URLEncoder.encode(senderName, StandardCharsets.UTF_8.name())

        var consentId = UUID.randomUUID().toString().replace("-", "")
        val canResume = payload.bytes.size in 1..ResumeUploadStore.MAX && resumeSupported(normalized)
        execution?.capabilities(canResume,true)
        execution?.checkpoint()
        val receiptKey=NetworkHelpers.sha256Hex((sha256+"|"+payload.filename).toByteArray(StandardCharsets.UTF_8))
        val store=if(canResume) UploadCheckpointStore(File(com.cremacloud.core.getPlatformInfo().defaultStorageRoot,"transfer-checkpoints")) else null
        val checkpointKey=NetworkHelpers.sha256Hex(listOf(normalized,senderName,senderDeviceType,sha256,payload.filename,payload.mimeType).joinToString("\u0000").toByteArray(StandardCharsets.UTF_8))
        val mark=store?.open(checkpointKey,payload.bytes.size,sentAt)
        if(mark!=null)consentId=mark.consent
        val initial = try { if (canResume) {
            uploadResumable(normalized, payload.bytes, encodedName, payload.mimeType, encodedSender, senderDeviceType, sha256, requireNotNull(mark),requireNotNull(store),checkpointKey, execution, onProgress)
        } else {
        val conn = (URI.create("$normalized/api/v1/test-files/upload").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            connectTimeout = connectTimeoutMs
            readTimeout = maxOf(readTimeoutMs, 110_000) // interoperability with legacy firmware
            setRequestProperty("X-Crema-Consent-Id", consentId)
            setRequestProperty("X-Crema-Sent-At",sentAt)
            useCaches = false
            doOutput = true
            setRequestProperty("Content-Type", payload.mimeType.ifBlank { "application/octet-stream" })
            setRequestProperty("X-Crema-Filename", encodedName)
            setRequestProperty("X-Crema-Mime", payload.mimeType)
            setRequestProperty("X-Crema-Sender", encodedSender)
            setRequestProperty("X-Crema-Device-Type", senderDeviceType)
            setRequestProperty("X-Crema-Sha256", sha256)
            setFixedLengthStreamingMode(payload.bytes.size)
        }

        try {
            conn.outputStream.use { stream ->
                val meter = com.cremacloud.core.TransferMeter()
                var sent = 0
                while (sent < payload.bytes.size) {
                    execution?.checkpoint()
                    val step = minOf(64 * 1024, payload.bytes.size - sent)
                    stream.write(payload.bytes, sent, step)
                    sent += step
                    meter.sample(sent.toLong(), payload.bytes.size.toLong(), sent == payload.bytes.size)?.let(onProgress)
                }
            }
            execution?.capabilities(false,false)
            val status = conn.responseCode
            val stream = if (status in 200..399) conn.inputStream else conn.errorStream
            status to (stream?.use { it.readBytes() } ?: ByteArray(0))
        } finally {
            conn.disconnect()
        }

        }

        } catch(e:TransferCancelled){store?.finish(checkpointKey);throw e}
        val (code,respBytes) = if (initial.first==202 &&
            JsonCodec.parseObject(String(initial.second, StandardCharsets.UTF_8)).stringOrNull("status")=="awaiting_consent") {
            onProgress(com.cremacloud.core.TransferSample(payload.bytes.size.toLong(),payload.bytes.size.toLong(),null))
            try { awaitConsent(normalized,consentId,execution) } catch(e:TransferCancelled){store?.finish(checkpointKey);throw e}
        } else initial
        val respText = String(respBytes, StandardCharsets.UTF_8)
        if (code !in 200..299) {
            val decline=code==403 && listOf("rechaz","cancelad","declined","denied").any{it in respText.lowercase()}
            if(decline)store?.finish(checkpointKey)
            throw RemoteStorageError(receiptKey,decline,tr("core_http_upload_file", code, payload.filename, respText))
        }

        val obj = JsonCodec.parseObject(respText)
        if (obj.stringOrNull("status") != "stored" || obj.boolOrNull("verified_sha256") != true)
            throw RemoteStorageError(receiptKey,false,"Receiver did not confirm verified storage")
        store?.finish(checkpointKey)
        val preview = if (TestTransferServerStore.isImageFile(payload.filename, payload.mimeType) && payload.bytes.size <= 1 * 1024 * 1024) {
            payload.bytes
        } else {
            null
        }
        TransferredFileRecord(
            id = obj.stringOrNull("id") ?: UUID.randomUUID().toString(),
            filename = payload.filename,
            mimeType = payload.mimeType,
            sizeBytes = payload.bytes.size,
            sha256 = sha256,
            sha256Valid = obj.boolOrNull("verified_sha256") ?: true,
            direction = TransferDirection.SENT_TO_SERVER,
            remoteReceiptKey=receiptKey, sentAtUtc=mark?.started?:sentAt,
            receivedAtUtc=obj.stringOrNull("received_at")?.takeIf { it.length<=40 && runCatching{java.time.Instant.parse(it)}.isSuccess }
                ?: obj.longOrNull("received_epoch")?.takeIf { it in 1..253402300799L }?.let { java.time.Instant.ofEpochSecond(it).toString() },
            elapsedMillis=(System.nanoTime()-startNanos)/1_000_000L,
            peerName = normalized,
            transport = transportFor(normalized),
            savedPath = file.sourceUri,
            previewBytes = preview,
            timestamp = NetworkHelpers.currentIsoUtc()
        )
    }

    /** A v1 receiver returns 202 without holding a socket. Renew only this offer;
     * healthy wait has no human deadline. Network interruption remains bounded. */
    private suspend fun awaitConsent(base:String,id:String,execution:TransferExecution?):Pair<Int,ByteArray> {
        val url=URI.create("$base/api/v1/test-files/consent/$id").toURL()
        fun read(cancel:Boolean=false):Pair<Int,ByteArray> {
            val c=url.openConnection() as HttpURLConnection
            try {
                c.connectTimeout=minOf(connectTimeoutMs,3000);c.readTimeout=minOf(readTimeoutMs,4000)
                c.useCaches=false
                if(cancel){c.requestMethod="POST";c.doOutput=true;c.setFixedLengthStreamingMode(0);c.outputStream.close()}
                val code=c.responseCode
                val input=if(code in 200..299)c.inputStream else c.errorStream
                return code to (input?.use { stream ->
                    val buf=ByteArray(2048);var n=0
                    while(n<buf.size){val count=stream.read(buf,n,buf.size-n);if(count<0)break;n+=count}
                    buf.copyOf(n)
                }?:ByteArray(0))
            } finally{c.disconnect()}
        }
        execution?.capabilities(false,true)
        var missed=0
        try{
            while(true){
                execution?.checkpoint()
                val result=try{read()}catch(e:IOException){if(++missed>=5)throw e;delay(1200);continue}
                if(result.first!=202)return result
                if(JsonCodec.parseObject(String(result.second,StandardCharsets.UTF_8)).stringOrNull("status")!="awaiting_consent")
                    throw IOException("Invalid consent reply")
                missed=0;delay(1200)
            }
        }catch(cancelled:kotlinx.coroutines.CancellationException){
            runCatching { read(true) };throw cancelled
        }
    }

    override suspend fun reportOutboxFailure(baseUrl:String,item:OutboxFileSummary):Boolean = withContext(Dispatchers.IO){
        if(item.receiptVersion!=1 || !Regex("[a-zA-Z0-9_-]{1,47}").matches(item.id) ||
                !Regex("[a-fA-F0-9]{64}").matches(item.sha256)) return@withContext false
        val base=NetworkHelpers.normalizeBaseUrl(baseUrl)
        val conn=URI.create("$base/api/v1/test-files/outbox-error/${item.id}").toURL().openConnection() as HttpURLConnection
        try {
            conn.instanceFollowRedirects=false;conn.requestMethod="POST"
            conn.connectTimeout=connectTimeoutMs;conn.readTimeout=readTimeoutMs
            conn.setRequestProperty("X-Crema-Sha256",item.sha256)
            conn.doOutput=true;conn.setFixedLengthStreamingMode(0);conn.outputStream.close()
            conn.responseCode==200
        } finally { conn.disconnect() }
    }

    override suspend fun declineOutbox(baseUrl:String,item:OutboxFileSummary):Boolean = withContext(Dispatchers.IO){
        if(!Regex("[a-zA-Z0-9_-]{1,96}").matches(item.id)||!Regex("[a-fA-F0-9]{64}").matches(item.sha256)) return@withContext false
        val base=NetworkHelpers.normalizeBaseUrl(baseUrl)
        val conn=URI.create("$base/api/v1/test-files/outbox-deny/${item.id}").toURL().openConnection() as HttpURLConnection
        try{
            conn.requestMethod="POST";conn.connectTimeout=connectTimeoutMs;conn.readTimeout=readTimeoutMs
            conn.setRequestProperty("X-Crema-Sha256",item.sha256)
            conn.doOutput=true;conn.setFixedLengthStreamingMode(0);conn.outputStream.close()
            (conn.responseCode==200).also { if(it)partialDownloads.discard(base,item) }
        }finally{conn.disconnect()}
    }

    private fun resumeSupported(baseUrl: String): Boolean {
        val conn = URI.create(baseUrl + ResumeUploadStore.PATH).toURL().openConnection() as HttpURLConnection
        try {
            conn.connectTimeout = connectTimeoutMs
            conn.readTimeout = readTimeoutMs
            conn.requestMethod = "GET"
            return when (val status = conn.responseCode) {
                404, 405 -> false
                200 -> JsonCodec.parseObject(conn.inputStream.bufferedReader().use { it.readText() })
                    .intOrNull("resume_version") == 1
                else -> throw IOException("Resume negotiation HTTP $status")
            }
        } finally { conn.disconnect() }
    }

    private suspend fun uploadResumable(
        baseUrl: String, bytes: ByteArray, filename: String, mime: String, sender: String, type: String,
        sha: String, mark:UploadCheckpointStore.Mark, store:UploadCheckpointStore,checkpointKey:String, execution:TransferExecution?, onProgress: (com.cremacloud.core.TransferSample) -> Unit
    ): Pair<Int, ByteArray> {
        val id=mark.id;val consentId=mark.consent;val sentAt=mark.started
        val meter = com.cremacloud.core.TransferMeter()
        var offset = mark.offset
        while (offset < bytes.size) {
            execution?.checkpoint()
            val block = bytes.copyOfRange(offset, minOf(offset + ResumeUploadStore.BLOCK, bytes.size))
            var response: Pair<Int, ByteArray>? = null
            var lastError: IOException? = null
            var attempt=0
            while(attempt<=4) {
                coroutineContext.ensureActive()
                execution?.checkpoint()
                response = null
                val conn = URI.create(baseUrl + ResumeUploadStore.PATH).toURL().openConnection() as HttpURLConnection
                try {
                    conn.requestMethod = "POST"
                    conn.connectTimeout = connectTimeoutMs
                    conn.readTimeout = if (offset + block.size == bytes.size) maxOf(readTimeoutMs, 110_000) else readTimeoutMs
                    conn.useCaches = false
                    conn.doOutput = true
                    conn.setRequestProperty("Content-Type", "application/octet-stream")
                    mapOf("Resume-Id" to id, "Offset" to offset.toString(), "Total" to bytes.size.toString(),
                        "Filename" to filename, "Mime" to mime.ifBlank { "application/octet-stream" },
                        "Sender" to sender, "Device-Type" to type, "Sha256" to sha,
                        "Block-Sha256" to NetworkHelpers.sha256Hex(block), "Pause-Version" to "1", "Consent-Id" to consentId, "Sent-At" to sentAt).forEach { (k,v) ->
                            conn.setRequestProperty("X-Crema-$k", v)
                        }
                    conn.setFixedLengthStreamingMode(block.size)
                    conn.outputStream.use { it.write(block) }
                    val status = conn.responseCode
                    val stream = if (status in 200..399) conn.inputStream else conn.errorStream
                    response = status to (stream?.use { it.readBytes() } ?: ByteArray(0))
                    if(status==423 && runCatching { JsonCodec.parseObject(String(response!!.second,StandardCharsets.UTF_8)).stringOrNull("status")=="paused" }.getOrDefault(false)){
                        onProgress(com.cremacloud.core.TransferSample(offset.toLong(),bytes.size.toLong(),null,reconnecting=true))
                        delay(2000);continue
                    }
                    if (status !in listOf(502,503,504)) break
                } catch (e: IOException) {
                    lastError = e
                } finally { conn.disconnect() }
                if (attempt < 4) {
                    onProgress(com.cremacloud.core.TransferSample(offset.toLong(), bytes.size.toLong(), null, reconnecting = true))
                    delay(750L * (attempt + 1))
                }
                attempt++
            }
            val (status, body) = response ?: throw lastError ?: IOException("Connection interrupted")
            if (status !in 200..299) return status to body
            val obj = JsonCodec.parseObject(String(body, StandardCharsets.UTF_8))
            if(status==202 && offset+block.size==bytes.size && obj.stringOrNull("status")=="awaiting_consent") return status to body
            val expected = offset + block.size
            if (expected == bytes.size) {
                execution?.capabilities(false,false)
                if (obj.stringOrNull("status") != "stored" || obj.boolOrNull("verified_sha256") != true)
                    throw IOException("Receiver did not confirm verified storage")
                meter.sample(expected.toLong(), bytes.size.toLong(), true)?.let(onProgress)
                return status to body
            }
            if (obj.stringOrNull("status") != "partial" || obj.intOrNull("offset") != expected)
                throw IOException("Receiver returned an invalid resume boundary")
            store.write(checkpointKey,mark.copy(offset=expected))
            offset = expected
            meter.sample(offset.toLong(), bytes.size.toLong())?.let(onProgress)
        }
        throw IOException("Invalid empty transfer")
    }

    override suspend fun listOutbox(baseUrl: String): List<OutboxFileSummary> = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val conn = (URI.create("$normalized/api/v1/test-files/outbox").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "GET"
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            useCaches = false
        }
        val (code, bytes) = try {
            val status = conn.responseCode
            val stream = if (status in 200..399) conn.inputStream else conn.errorStream
            status to (stream?.use { it.readBytes() } ?: ByteArray(0))
        } finally {
            conn.disconnect()
        }

        if (code !in 200..299) {
            throw IOException(tr("core_http_outbox", code))
        }
        val obj = JsonCodec.parseObject(String(bytes, StandardCharsets.UTF_8))
        val items = obj.arrayOrNull("files")?.items.orEmpty()
        val offers=items.mapNotNull { entry ->
            val fileObj = entry as? JsonValue.Obj ?: return@mapNotNull null
            OutboxFileSummary(
                id = fileObj.stringOrNull("id") ?: return@mapNotNull null,
                filename = fileObj.stringOrNull("filename") ?: "archivo.bin",
                mimeType = fileObj.stringOrNull("mime_type") ?: "application/octet-stream",
                sizeBytes = fileObj.intOrNull("size_bytes") ?: 0,
                sha256 = fileObj.stringOrNull("sha256") ?: "",
                createdAt = fileObj.stringOrNull("created_at") ?: "",
                receiptVersion = fileObj.intOrNull("receipt_version") ?: 0
            )
        }
        partialDownloads.reconcile(normalized,offers)
        val hasCheckpoint=offers.any { partialDownloads.progress(normalized,it)>0 }
        // Reconfirm capability before advertising the action. A temporarily
        // unreachable capability endpoint must not erase an otherwise valid prefix.
        val supported=hasCheckpoint && runCatching { resumeSupported(normalized) }.getOrDefault(false)
        offers.map { offer -> offer.copy(confirmedBytes=if(supported)partialDownloads.progress(normalized,offer) else 0) }
    }

    override fun localDownloadCheckpointBytes(baseUrl:String,item:OutboxFileSummary):Int =
        partialDownloads.progress(NetworkHelpers.normalizeBaseUrl(baseUrl),item)

    override suspend fun downloadOutboxFile(
        baseUrl: String,
        item: OutboxFileSummary,
        targetDir: String,
        execution: TransferExecution?,
        onProgress: (com.cremacloud.core.TransferSample) -> Unit
    ): TransferredFileRecord = withContext(Dispatchers.IO) {
        val startNanos=System.nanoTime()
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val resumable = item.sizeBytes in 1..ResumeUploadStore.MAX &&
            item.sha256.matches(Regex("[a-fA-F0-9]{64}")) && resumeSupported(normalized)
        if(!resumable) {
            partialDownloads.discard(normalized,item)
            if(item.confirmedBytes>0)throw IOException(tr("transfer_download_checkpoint_unavailable"))
        }
        execution?.capabilities(resumable,true)
        execution?.checkpoint()
        val target = File(targetDir)
        if ((!target.isDirectory && !target.mkdirs()) || (item.sizeBytes > 0 &&
                target.usableSpace < item.sizeBytes.toLong() * 3 + 1024 * 1024))
            throw IOException("Insufficient local storage")
        val (code, bytes) = if (resumable) 200 to downloadResumable(normalized,item,execution,onProgress) else {
        val conn = (URI.create("$normalized/api/v1/test-files/outbox/${item.id}").toURL().openConnection() as HttpURLConnection).apply {
            if(item.receiptVersion==1)setRequestProperty("X-Crema-Receipt-Version","1")
            requestMethod = "GET"
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            useCaches = false
        }
        try {
            val status = conn.responseCode
            val bytes = if (status !in 200..299) ByteArray(0) else conn.inputStream.use { stream ->
                val total = conn.getHeaderField("Content-Length")?.toLongOrNull()?.takeIf { it > 0 }
                    ?: item.sizeBytes.toLong().takeIf { it > 0 }
                val meter = com.cremacloud.core.TransferMeter()
                val output = java.io.ByteArrayOutputStream()
                val buffer = ByteArray(64 * 1024)
                while (true) {
                    execution?.checkpoint()
                    val count = stream.read(buffer)
                    if (count < 0) break
                    output.write(buffer, 0, count)
                    meter.sample(output.size().toLong(), total)?.let(onProgress)
                }
                meter.sample(output.size().toLong(), total, force = true)?.let(onProgress)
                output.toByteArray()
            }
            status to bytes
        } finally {
            conn.disconnect()
        }
        }
        if (code !in 200..299) {
            throw IOException(tr("core_http_download_item", code, item.filename))
        }
        execution?.checkpoint()
        execution?.capabilities(false,false)
        val actualSha = NetworkHelpers.sha256Hex(bytes)
        if (item.sha256.isNotBlank() && actualSha != item.sha256.lowercase()) {
            throw IOException(tr("core_download_sha_mismatch", item.filename))
        }

        val safeName = TestTransferServerStore.sanitizeFilename(item.filename)
        if (item.mimeType == LanSaveTree.MIME) {
            check(item.sha256.isNotBlank()) { tr("core_network_backup_missing_sha") }
            val transport = transportFor(normalized)
            val (backup, folder) = ReceivedBackups.receiveTree(
                safeName, bytes, normalized, transport.storageLabel, item.createdAt, File(targetDir, "CreamCloud-Recibidos")
            )
            if(resumable||item.receiptVersion==1) acknowledgeOutbox(normalized,item)
            return@withContext TransferredFileRecord(
                id = item.id, filename = backup.name, mimeType = item.mimeType,
                sizeBytes = bytes.size, sha256 = actualSha, sha256Valid = true,
                direction = TransferDirection.DOWNLOADED_FROM_SERVER, peerName = normalized,
                transport = transport, savedPath = folder.absolutePath, storageCategory = SAVES_FOLDER, previewBytes = null,
                receivedAtUtc=NetworkHelpers.currentIsoUtc(),elapsedMillis=(System.nanoTime()-startNanos)/1_000_000L,
            timestamp = NetworkHelpers.currentIsoUtc()
            )
        }

        if (AccountBackups.isTransferAccountZip(bytes)) {
            check(item.sha256.isNotBlank()) { tr("core_account_backup_missing_sha") }
            val transport = transportFor(normalized)
            val root = File(targetDir, "CreamCloud-Recibidos")
            val backup = ReceivedBackups.receiveAccount(safeName,bytes,normalized,transport.storageLabel,item.createdAt,root)
            if(resumable||item.receiptVersion==1) acknowledgeOutbox(normalized,item)
            return@withContext TransferredFileRecord(
                id=item.id, filename=backup.name, mimeType="application/zip", sizeBytes=bytes.size,
                sha256=actualSha, sha256Valid=true, direction=TransferDirection.DOWNLOADED_FROM_SERVER,
                peerName=normalized, transport=transport, savedPath=ReceivedBackups.accountReceiptPath(backup.id,root),
                storageCategory=ACCOUNTS_FOLDER, previewBytes=null, receivedAtUtc=NetworkHelpers.currentIsoUtc(),elapsedMillis=(System.nanoTime()-startNanos)/1_000_000L,timestamp=NetworkHelpers.currentIsoUtc()
            )
        }

        // Si el usuario definió una carpeta de destino, guardar ahí directamente
        // (sin duplicar en la carpeta interna).
        val category = transferFolder(safeName, bytes)
        val savedFromConfigured = saveDownloadedFileToConfiguredFolder(bytes, safeName, item.mimeType, category)

        val destFile = if (savedFromConfigured == null) {
            val dir = File(targetDir, category).apply { mkdirs() }
            File(dir, "${System.currentTimeMillis()}_$safeName").also { it.writeBytes(bytes) }
        } else {
            null
        }

        // Publica el archivo en un lugar visible (p. ej. Descargas en Android) para que
        // el usuario pueda encontrarlo con el explorador del dispositivo.
        val published = destFile?.let { publishDownloadedFile(it.absolutePath, safeName, item.mimeType, category) }

        val preview = if (TestTransferServerStore.isImageFile(safeName, item.mimeType) && bytes.size <= 1 * 1024 * 1024) {
            bytes
        } else {
            null
        }
        if(resumable||item.receiptVersion==1) acknowledgeOutbox(normalized,item)
        TransferredFileRecord(
            id = item.id,
            filename = safeName,
            mimeType = item.mimeType,
            sizeBytes = bytes.size,
            sha256 = actualSha,
            sha256Valid = true,
            direction = TransferDirection.DOWNLOADED_FROM_SERVER,
            peerName = normalized,
            transport = transportFor(normalized),
            savedPath = savedFromConfigured ?: published ?: destFile?.absolutePath,
            storageCategory = category,
            previewBytes = preview,
            receivedAtUtc=NetworkHelpers.currentIsoUtc(),elapsedMillis=(System.nanoTime()-startNanos)/1_000_000L,
            timestamp = NetworkHelpers.currentIsoUtc()
        )
    }

    internal suspend fun downloadResumable(baseUrl:String,item:OutboxFileSummary,execution:TransferExecution?,
        onProgress:(com.cremacloud.core.TransferSample)->Unit):ByteArray {
        require(item.sizeBytes in 1..ResumeUploadStore.MAX)
        val partial=partialDownloads.take(baseUrl,item)
        if(item.confirmedBytes>0 && (partial==null || partial.offset!=item.confirmedBytes))
            throw IOException(tr("transfer_download_checkpoint_unavailable"))
        val bytes=partial?.bytes?:ByteArray(item.sizeBytes)
        var offset=partial?.offset?:0
        val meter=com.cremacloud.core.TransferMeter()
        if(offset>0)meter.sample(offset.toLong(),bytes.size.toLong(),force=true)?.let(onProgress)
        try {
        while(offset<bytes.size){
            execution?.checkpoint()
            val length=minOf(ResumeUploadStore.BLOCK,bytes.size-offset)
            var chunk:ByteArray?=null
            var last:IOException?=null
            for(attempt in 0..4){
                coroutineContext.ensureActive()
                execution?.checkpoint()
                val conn=URI.create("$baseUrl/api/v1/test-files/outbox-block/${item.id}").toURL().openConnection() as HttpURLConnection
                try{
                    conn.connectTimeout=connectTimeoutMs;conn.readTimeout=readTimeoutMs
                    conn.setRequestProperty("X-Crema-Offset",offset.toString())
                    conn.setRequestProperty("X-Crema-Sha256",item.sha256)
                    val status=conn.responseCode
                    if(status!=200)throw IOException("Outbox block HTTP $status")
                    if(conn.getHeaderField("X-Crema-Offset")?.toIntOrNull()!=offset ||
                       conn.contentLength!=length)throw IOException("Invalid outbox boundary")
                    val candidate=ByteArray(length)
                    conn.inputStream.use{input->
                        var used=0
                        while(used<length){
                            val n=input.read(candidate,used,length-used)
                            if(n<0)throw IOException("Incomplete outbox block")
                            if(n==0)continue
                            used+=n
                        }
                    }
                    if(NetworkHelpers.sha256Hex(candidate)!=conn.getHeaderField("X-Crema-Block-Sha256"))
                        throw IOException("Invalid outbox block SHA-256")
                    chunk=candidate
                    break
                }catch(e:IOException){last=e}
                finally{conn.disconnect()}
                if(attempt<4){
                    onProgress(com.cremacloud.core.TransferSample(offset.toLong(),bytes.size.toLong(),null,reconnecting=true))
                    delay(750L*(attempt+1))
                }
            }
            val verified=chunk?:throw last?:IOException("Outbox transfer interrupted")
            verified.copyInto(bytes,offset)
            offset+=verified.size
            meter.sample(offset.toLong(),bytes.size.toLong(),offset==bytes.size)?.let(onProgress)
        }
        return bytes
        }catch(failure:IOException) {
            partialDownloads.remember(baseUrl,item,bytes,offset)
            throw failure
        }
    }

    /** The remote sender is marked delivered only after local verification and import.
     * If this ACK is lost, retry it without repeating the import. */
    private suspend fun acknowledgeOutbox(baseUrl:String,item:OutboxFileSummary){
        for(attempt in 0..2){
            coroutineContext.ensureActive()
            val conn=URI.create("$baseUrl/api/v1/test-files/outbox-ack/${item.id}").toURL().openConnection() as HttpURLConnection
            try{
                conn.connectTimeout=connectTimeoutMs;conn.readTimeout=readTimeoutMs
                conn.requestMethod="POST";conn.doOutput=true
                conn.setRequestProperty("X-Crema-Sha256",item.sha256)
                conn.setFixedLengthStreamingMode(0)
                conn.outputStream.close()
                if(conn.responseCode==200)return
            }catch(_:IOException){}
            finally{conn.disconnect()}
            if(attempt<2)delay(500L)
        }
        // Local receipt remains truthful; no claim of remote delivery confirmation.
    }

    private data class ObservedRtt(val route:String,val end:Long,val ms:Long)
    @Volatile private var observedRtt:ObservedRtt?=null
    override suspend fun checkMutualVerification(baseUrl: String): MutualVerificationStatus =
        withContext(Dispatchers.IO) {
            val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
            val began=System.nanoTime()
            val previous=observedRtt?.takeIf{it.route==normalized && began-it.end in 0L..10_000_000_000L}
            val conn = (URI.create("$normalized/api/v1/verify-status").toURL().openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                previous?.let{setRequestProperty("X-Crema-Live-Rtt-Ms",it.ms.toString())}
                connectTimeout = minOf(connectTimeoutMs,1500)
                readTimeout = minOf(readTimeoutMs,2000)
                useCaches = false
            }
            val (code, bytes) = try {
                val status = conn.responseCode
                val stream = if (status in 200..399) conn.inputStream else conn.errorStream
                status to (stream?.use { it.readBytes() } ?: ByteArray(0))
            } finally {
                conn.disconnect()
            }
            if (code !in 200..299) {
                throw IOException(tr("core_http_verification_status", code))
            }
            val obj = JsonCodec.parseObject(String(bytes, StandardCharsets.UTF_8))
            val end=System.nanoTime()
            val elapsed=((end-began)/1_000_000L).takeIf{it in 0L..60_000L && obj.boolOrNull("mutual_verified")==true}
            observedRtt=elapsed?.let{ObservedRtt(normalized,end,it)}
            MutualVerificationStatus(
                liveLatencyMs=elapsed,
                mutualVerified = obj.boolOrNull("mutual_verified") ?: false,
                serverName = obj.stringOrNull("server_name"),
                serverDeviceType = obj.stringOrNull("server_device_type"),
                dockProbe = com.cremacloud.core.DockProbePhase.entries.firstOrNull {
                    it.name == obj.stringOrNull("dock_probe_phase")
                }?.let { com.cremacloud.core.DockProbeStatus(it, obj.longOrNull("dock_probe_ms")?.takeIf { ms -> ms in 0L..60_000L }, obj.boolOrNull("dock_measure_here") == true, obj.stringOrNull("dock_request_id")) },
                closedByServer = obj.boolOrNull("closed_by_server") == true,
                reconnectChallenge = obj.stringOrNull("reconnect_challenge"),
                recentActivity = if (obj.boolOrNull("mutual_verified") == true) {
                    obj.arrayOrNull("recent_activity")?.items.orEmpty().take(6).mapNotNull { value ->
                        val row = value as? JsonValue.Obj ?: return@mapNotNull null
                        val name = row.stringOrNull("name")?.takeIf { it.isNotBlank() }?.take(160) ?: return@mapNotNull null
                        val state = row.stringOrNull("state")?.takeIf { it in setOf("received","partial","delivered") } ?: return@mapNotNull null
                        val bytes = row.longOrNull("bytes") ?: return@mapNotNull null
                        val total = row.longOrNull("total") ?: return@mapNotNull null
                        if(total <= 0 || bytes !in 0..total) null else PeerRecentTransfer(name,state,bytes,total)
                    }
                } else emptyList()
            )
        }

    override suspend fun reportVerification(baseUrl: String, senderName: String, senderDeviceType: String): Boolean =
        sendVerification(baseUrl, jsonObjectOf("success" to true, "name" to senderName.ifBlank { "CremaClient" },
            "type" to senderDeviceType))

    override suspend fun publishDockProbe(baseUrl: String, senderName: String, senderType: String,
        status: com.cremacloud.core.DockProbeStatus): Boolean =
        sendVerification(baseUrl, jsonObjectOf("name" to senderName, "type" to senderType,
            "dock_probe_phase" to status.phase.name, "dock_probe_ms" to status.latencyMs, "dock_request_id" to status.requestId))

    private suspend fun sendVerification(baseUrl: String, fields: JsonValue.Obj): Boolean = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val body = JsonCodec.stringify(fields).toByteArray(StandardCharsets.UTF_8)
        val conn = (URI.create("$normalized/api/v1/verify-report").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            doOutput = true
            setRequestProperty("Content-Type", "application/json; charset=utf-8")
            setFixedLengthStreamingMode(body.size)
        }
        try {
            conn.outputStream.use { it.write(body) }
            conn.responseCode in 200..299
        } finally { conn.disconnect() }
    }

    override suspend fun clearRemoteHistory(baseUrl: String): Boolean = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val conn = (URI.create("$normalized/api/v1/test-files/clear-history").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            useCaches = false
            doOutput = true
            setFixedLengthStreamingMode(0)
        }
        try {
            val code = conn.responseCode
            code in 200..299
        } finally {
            conn.disconnect()
        }
    }

    override suspend fun notifyDisconnect(baseUrl: String): Boolean = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val conn = (URI.create("$normalized/api/v1/connection/close").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            useCaches = false
            doOutput = true
            setFixedLengthStreamingMode(0)
        }
        try {
            val code = conn.responseCode
            code in 200..299
        } finally {
            conn.disconnect()
        }
    }

    private fun transportFor(url: String): PeerTransport {
        val lower = url.lowercase()
        return if (lower.contains("127.0.0.1") || lower.contains("localhost")) {
            PeerTransport.USB
        } else {
            PeerTransport.LAN
        }
    }
}
