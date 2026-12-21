package com.cremacloud.testtransfer

import com.cremacloud.core.DeviceType
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.JsonCodec
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.network.HttpParseException
import com.cremacloud.network.HttpRequest
import com.cremacloud.network.HttpWire
import com.cremacloud.network.NetworkHelpers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.io.File
import java.io.OutputStream
import java.net.URLDecoder
import java.nio.charset.StandardCharsets
import java.util.UUID
import java.util.concurrent.ConcurrentHashMap

// MÓDULO ACTIVO DE PRUEBA: implementación temporal del intercambio de archivos/imágenes.

internal class TestTransferServerStore(
    private val recordHistory: (TransferredFileRecord) -> Unit = {},
    private val publishIncoming: (bytes: ByteArray, internalPath: String, filename: String, mime: String) -> String? =
        { bytes, path, name, mime ->
            val category = File(path).parentFile?.name ?: MULTIMEDIA_FOLDER
            saveReceivedFileToConfiguredFolder(bytes, name, mime, category) ?: publishReceivedFile(path, name, mime, category)
        }
) : TestTransferServerBridge {
    private val _receivedFiles = MutableStateFlow<List<TransferredFileRecord>>(emptyList())
    override val receivedFiles: StateFlow<List<TransferredFileRecord>> = _receivedFiles.asStateFlow()

    private val _outboxFiles = MutableStateFlow<List<OutboxFileSummary>>(emptyList())
    override val outboxFiles: StateFlow<List<OutboxFileSummary>> = _outboxFiles.asStateFlow()

    private val outboxPayloads = ConcurrentHashMap<String, Pair<OutboxFileSummary, File>>()

    @Volatile
    private var baseTransfersDir: File = File(System.getProperty("java.io.tmpdir"), "crema_test_transfers")

    internal var backupReceiptsRoot: File? = null

    fun configureStorageRoot(storageRoot: String) {
        val dir = File(storageRoot, "test_transfers")
        dir.resolve("received").mkdirs()
        dir.resolve("outbox").mkdirs()
        baseTransfersDir = dir
    }

    override fun stageFileForClients(file: PickedTestFile): OutboxFileSummary {
        val payload = LanSaveTree.forTransfer(file)
        val outboxDir = baseTransfersDir.resolve("outbox").apply { mkdirs() }
        val id = UUID.randomUUID().toString()
        val safeName = sanitizeFilename(payload.filename)
        val destFile = File(outboxDir, "${id}_$safeName")
        destFile.writeBytes(payload.bytes)

        val sha = NetworkHelpers.sha256Hex(payload.bytes)
        val summary = OutboxFileSummary(
            id = id,
            filename = safeName,
            mimeType = payload.mimeType.ifBlank { guessMimeType(safeName) },
            sizeBytes = payload.bytes.size,
            sha256 = sha,
            createdAt = NetworkHelpers.currentIsoUtc()
        )
        outboxPayloads[id] = summary to destFile
        recordHistory(summary.asHistoryEntry(TransferDirection.STAGED_ON_SERVER))
        _outboxFiles.update { current -> (listOf(summary) + current).take(30) }
        return summary
    }

    private fun OutboxFileSummary.asHistoryEntry(
        direction: TransferDirection,
        transport: PeerTransport? = null
    ) = TransferredFileRecord(
        id, filename, mimeType, sizeBytes, sha256, true, direction, "Red local",
        null, null, createdAt, transport = transport
    )

    private fun transportFor(remoteIp: String): PeerTransport =
        if (remoteIp.startsWith("127.") || remoteIp == "localhost" || remoteIp == "::1") PeerTransport.USB
        else PeerTransport.LAN

    override fun clearAll() {
        _receivedFiles.value = emptyList()
        _outboxFiles.value = emptyList()
        outboxPayloads.clear()
    }

    fun handleRequest(req: HttpRequest, remoteIp: String, output: OutputStream): Boolean {
        val path = req.path
        if (!path.startsWith("/api/v1/test-files")) return false

        when {
            req.method == "POST" && path == "/api/v1/test-files/upload" -> {
                handleUpload(req, remoteIp, output)
                return true
            }

            req.method == "GET" && path == "/api/v1/test-files/outbox" -> {
                val items = _outboxFiles.value.map { item ->
                    jsonObjectOf(
                        "id" to item.id,
                        "filename" to item.filename,
                        "mime_type" to item.mimeType,
                        "size_bytes" to item.sizeBytes,
                        "sha256" to item.sha256,
                        "created_at" to item.createdAt
                    )
                }
                HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("files" to items)))
                return true
            }

            req.method == "GET" && path.startsWith("/api/v1/test-files/outbox/") -> {
                val id = path.removePrefix("/api/v1/test-files/outbox/").trim('/')
                val entry = outboxPayloads[id]
                if (entry == null || !entry.second.isFile) {
                    HttpWire.writeJson(output, 404, "Not Found", JsonCodec.stringify(jsonObjectOf("error" to "File not found")))
                    return true
                }
                val (summary, file) = entry
                val bytes = file.readBytes()
                HttpWire.writeResponse(
                    output = output,
                    statusCode = 200,
                    reasonPhrase = "OK",
                    contentType = summary.mimeType,
                    body = bytes
                )
                recordHistory(summary.asHistoryEntry(TransferDirection.SENT_TO_SERVER, transportFor(remoteIp)))
                return true
            }

            else -> {
                HttpWire.writeJson(output, 404, "Not Found", JsonCodec.stringify(jsonObjectOf("error" to "Unknown test-files route")))
                return true
            }
        }
    }

    fun handleWiiUTest(req: HttpRequest, remoteIp: String, output: OutputStream) {
        if (req.body.isEmpty()) throw HttpParseException(400, "La Wii U no envió contenido")
        val stored = storeReceived(
            bytes = req.body,
            safeName = "prueba-wiiu-${UUID.randomUUID()}.txt",
            mime = "text/plain; charset=utf-8",
            sender = "Wii U",
            senderDeviceType = DeviceType.WIIU_APP.wireValue,
            remoteIp = remoteIp,
            actualSha = NetworkHelpers.sha256Hex(req.body),
            sha256Verified = false,
            transport = PeerTransport.LAN
        )
        val record = stored.record
        HttpWire.writeJson(
            output, 201, "Created",
            JsonCodec.stringify(jsonObjectOf("status" to "stored", "size_bytes" to record.sizeBytes))
        )
    }

    private fun handleUpload(req: HttpRequest, remoteIp: String, output: OutputStream) {
        val rawName = req.headers["x-crema-filename"]?.let {
            runCatching { URLDecoder.decode(it, StandardCharsets.UTF_8.name()) }.getOrDefault(it)
        } ?: "archivo_recibido.bin"
        val safeName = sanitizeFilename(rawName)
        val mime = req.headers["x-crema-mime"]?.ifBlank { null } ?: guessMimeType(safeName)
        val sender = req.headers["x-crema-sender"]?.let {
            runCatching { URLDecoder.decode(it, StandardCharsets.UTF_8.name()) }.getOrDefault(it)
        }?.ifBlank { remoteIp } ?: remoteIp
        val senderDeviceType = req.headers["x-crema-device-type"]?.ifBlank { null }
        val declaredSha = req.headers["x-crema-sha256"]?.lowercase().orEmpty()
        val actualSha = NetworkHelpers.sha256Hex(req.body)
        val valid = declaredSha == actualSha || (declaredSha.isEmpty() && mime != LanSaveTree.MIME)

        if (!valid) {
            throw HttpParseException(400, "SHA-256 inválido para $safeName")
        }

        val stored = storeReceived(req.body, safeName, mime, sender, senderDeviceType, remoteIp, actualSha)
        val record = stored.record
        val ack = JsonCodec.stringify(
            jsonObjectOf(
                "id" to record.id,
                "status" to "stored",
                "filename" to record.filename,
                "size_bytes" to record.sizeBytes,
                "sha256" to record.sha256,
                "verified_sha256" to record.sha256Valid,
                "saved_path" to stored.internalPath
            )
        )
        HttpWire.writeJson(output, 200, "OK", ack)
    }

    private data class StoredFile(val record: TransferredFileRecord, val internalPath: String)

    private fun storeReceived(
        bytes: ByteArray,
        safeName: String,
        mime: String,
        sender: String,
        senderDeviceType: String?,
        remoteIp: String,
        actualSha: String,
        sha256Verified: Boolean = true,
        transport: PeerTransport = transportFor(remoteIp)
    ): StoredFile {
        if (mime == LanSaveTree.MIME) {
            check(sha256Verified) { "Falta verificar el respaldo." }
            val (backup, folder) = try {
                val root = backupReceiptsRoot
                if (root == null) ReceivedBackups.receiveTree(safeName, bytes, sender, transport.labelEs)
                else ReceivedBackups.receiveTree(safeName, bytes, sender, transport.labelEs, receiptRoot = root)
            } catch (bad: IllegalArgumentException) {
                throw HttpParseException(400, bad.message ?: "Carpeta de guardado inválida")
            }
            val record = TransferredFileRecord(
                id = backup.id, filename = backup.name, mimeType = mime, sizeBytes = bytes.size,
                sha256 = actualSha, sha256Valid = true, direction = TransferDirection.RECEIVED_FROM_CLIENT,
                peerName = "$sender ($remoteIp)", peerDeviceType = senderDeviceType, peerDeviceName = sender,
                transport = transport, savedPath = folder.absolutePath, storageCategory = SAVES_FOLDER, previewBytes = null,
                timestamp = NetworkHelpers.currentIsoUtc()
            )
            recordHistory(record)
            _receivedFiles.update { (listOf(record) + it.filter { previous -> previous.id != record.id }).take(50) }
            return StoredFile(record, folder.absolutePath)
        }
        val category = transferFolder(safeName, bytes)
        val recvDir = baseTransfersDir.resolve("received").resolve(category).apply { mkdirs() }
        val id = UUID.randomUUID().toString()
        val destFile = File(recvDir, "${id}_$safeName")
        destFile.writeBytes(bytes)

        val publishedPath = publishIncoming(bytes, destFile.absolutePath, safeName, mime)

        val preview = if (isImageFile(safeName, mime) && bytes.size <= MAX_PREVIEW_BYTES) {
            bytes
        } else {
            null
        }
        val record = TransferredFileRecord(
            id = id,
            filename = safeName,
            mimeType = mime,
            sizeBytes = bytes.size,
            sha256 = actualSha,
            sha256Valid = sha256Verified,
            direction = TransferDirection.RECEIVED_FROM_CLIENT,
            peerName = "$sender ($remoteIp)",
            peerDeviceType = senderDeviceType,
            peerDeviceName = sender,
            transport = transport,
            savedPath = publishedPath ?: destFile.absolutePath,
            storageCategory = category,
            previewBytes = preview,
            timestamp = NetworkHelpers.currentIsoUtc()
        )
        recordHistory(record)
        _receivedFiles.update { current -> (listOf(record) + current).take(50) }

        return StoredFile(record, destFile.absolutePath)
    }

    companion object {
        fun sanitizeFilename(name: String): String {
            val base = name.substringAfterLast('/').substringAfterLast('\\').trim()
            val cleaned = base.replace(Regex("[^a-zA-Z0-9._\\- ]"), "_")
            return cleaned.ifBlank { "archivo.bin" }
        }

        fun guessMimeType(filename: String): String = when (filename.substringAfterLast('.', "").lowercase()) {
            "png" -> "image/png"
            "jpg", "jpeg" -> "image/jpeg"
            "webp" -> "image/webp"
            "gif" -> "image/gif"
            "bmp" -> "image/bmp"
            "txt", "log" -> "text/plain; charset=utf-8"
            "json" -> "application/json"
            "zip" -> "application/zip"
            else -> "application/octet-stream"
        }

        fun isImageFile(filename: String, mimeType: String): Boolean {
            return mimeType.startsWith("image/", ignoreCase = true) ||
                filename.substringAfterLast('.', "").lowercase() in setOf("png", "jpg", "jpeg", "webp", "gif", "bmp")
        }

        const val MAX_PREVIEW_BYTES = 1024 * 1024
    }
}
