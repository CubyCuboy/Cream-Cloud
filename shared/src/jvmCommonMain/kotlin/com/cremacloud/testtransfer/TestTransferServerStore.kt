package com.cremacloud.testtransfer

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

internal class TestTransferServerStore : TestTransferServerBridge {
    private val _receivedFiles = MutableStateFlow<List<TransferredFileRecord>>(emptyList())
    override val receivedFiles: StateFlow<List<TransferredFileRecord>> = _receivedFiles.asStateFlow()

    private val _outboxFiles = MutableStateFlow<List<OutboxFileSummary>>(emptyList())
    override val outboxFiles: StateFlow<List<OutboxFileSummary>> = _outboxFiles.asStateFlow()

    private val outboxPayloads = ConcurrentHashMap<String, Pair<OutboxFileSummary, File>>()

    @Volatile
    private var baseTransfersDir: File = File(System.getProperty("java.io.tmpdir"), "crema_test_transfers")

    fun configureStorageRoot(storageRoot: String) {
        val dir = File(storageRoot, "test_transfers")
        dir.resolve("received").mkdirs()
        dir.resolve("outbox").mkdirs()
        baseTransfersDir = dir
    }

    override fun stageFileForClients(file: PickedTestFile): OutboxFileSummary {
        val outboxDir = baseTransfersDir.resolve("outbox").apply { mkdirs() }
        val id = UUID.randomUUID().toString()
        val safeName = sanitizeFilename(file.filename)
        val destFile = File(outboxDir, "${id}_$safeName")
        destFile.writeBytes(file.bytes)

        val sha = NetworkHelpers.sha256Hex(file.bytes)
        val summary = OutboxFileSummary(
            id = id,
            filename = safeName,
            mimeType = file.mimeType.ifBlank { guessMimeType(safeName) },
            sizeBytes = file.bytes.size,
            sha256 = sha,
            createdAt = NetworkHelpers.currentIsoUtc()
        )
        outboxPayloads[id] = summary to destFile
        _outboxFiles.update { current -> (listOf(summary) + current).take(30) }
        return summary
    }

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
                return true
            }

            else -> {
                HttpWire.writeJson(output, 404, "Not Found", JsonCodec.stringify(jsonObjectOf("error" to "Unknown test-files route")))
                return true
            }
        }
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
        val transport = if (remoteIp.startsWith("127.") || remoteIp == "localhost" || remoteIp == "::1") {
            PeerTransport.USB
        } else {
            PeerTransport.LAN
        }
        val declaredSha = req.headers["x-crema-sha256"]?.lowercase().orEmpty()
        val actualSha = NetworkHelpers.sha256Hex(req.body)
        val valid = declaredSha.isEmpty() || declaredSha == actualSha

        if (!valid) {
            throw HttpParseException(400, "SHA-256 inválido para $safeName")
        }

        val recvDir = baseTransfersDir.resolve("received").apply { mkdirs() }
        val stamp = System.currentTimeMillis()
        val destFile = File(recvDir, "${stamp}_$safeName")
        destFile.writeBytes(req.body)

        // 1) Si el usuario definió una carpeta de destino, guardar ahí directamente.
        val savedFromConfigured = saveReceivedFileToConfiguredFolder(req.body, safeName, mime)

        // 2) Como respaldo, publica en un lugar visible (p. ej. Descargas en Android)
        //    para que el usuario pueda acceder a lo recibido aunque la app esté cerrada.
        val publishedPath = if (savedFromConfigured == null) {
            publishReceivedFile(destFile.absolutePath, safeName, mime)
        } else {
            null
        }

        val preview = if (isImageFile(safeName, mime) && req.body.size <= MAX_PREVIEW_BYTES) {
            req.body
        } else {
            null
        }
        val id = UUID.randomUUID().toString()
        val record = TransferredFileRecord(
            id = id,
            filename = safeName,
            mimeType = mime,
            sizeBytes = req.body.size,
            sha256 = actualSha,
            sha256Valid = true,
            direction = TransferDirection.RECEIVED_FROM_CLIENT,
            peerName = "$sender ($remoteIp)",
            peerDeviceType = senderDeviceType,
            peerDeviceName = sender,
            transport = transport,
            savedPath = savedFromConfigured ?: publishedPath ?: destFile.absolutePath,
            previewBytes = preview,
            timestamp = NetworkHelpers.currentIsoUtc()
        )
        _receivedFiles.update { current -> (listOf(record) + current).take(50) }

        val ack = JsonCodec.stringify(
            jsonObjectOf(
                "id" to id,
                "status" to "stored",
                "filename" to safeName,
                "size_bytes" to req.body.size,
                "sha256" to actualSha,
                "verified_sha256" to true,
                "saved_path" to destFile.absolutePath
            )
        )
        HttpWire.writeJson(output, 200, "OK", ack)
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
