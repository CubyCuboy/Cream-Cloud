package com.cremacloud.testtransfer

import com.cremacloud.core.JsonCodec
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.JsonValue
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.network.NetworkHelpers
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URI
import java.net.URLEncoder
import java.nio.charset.StandardCharsets
import java.util.UUID

// MÓDULO ACTIVO DE PRUEBA: implementación temporal del intercambio de archivos/imágenes.

class HttpTestTransferClient(
    private val connectTimeoutMs: Int = 5000,
    private val readTimeoutMs: Int = 20000
) : TestTransferClientBridge {

    override suspend fun uploadFile(
        baseUrl: String,
        senderName: String,
        senderDeviceType: String,
        file: PickedTestFile,
        onProgress: (com.cremacloud.core.TransferSample) -> Unit
    ): TransferredFileRecord = withContext(Dispatchers.IO) {
        val payload = LanSaveTree.forTransfer(file)
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val sha256 = NetworkHelpers.sha256Hex(payload.bytes)
        val encodedName = URLEncoder.encode(payload.filename, StandardCharsets.UTF_8.name())
        val encodedSender = URLEncoder.encode(senderName, StandardCharsets.UTF_8.name())

        val conn = (URI.create("$normalized/api/v1/test-files/upload").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "POST"
            connectTimeout = connectTimeoutMs
            readTimeout = maxOf(readTimeoutMs, 110_000) // Wii U allows 90 seconds to confirm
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

        val (code, respBytes) = try {
            conn.outputStream.use { stream ->
                val meter = com.cremacloud.core.TransferMeter()
                var sent = 0
                while (sent < payload.bytes.size) {
                    val step = minOf(64 * 1024, payload.bytes.size - sent)
                    stream.write(payload.bytes, sent, step)
                    sent += step
                    meter.sample(sent.toLong(), payload.bytes.size.toLong(), sent == payload.bytes.size)?.let(onProgress)
                }
            }
            val status = conn.responseCode
            val stream = if (status in 200..399) conn.inputStream else conn.errorStream
            status to (stream?.use { it.readBytes() } ?: ByteArray(0))
        } finally {
            conn.disconnect()
        }

        val respText = String(respBytes, StandardCharsets.UTF_8)
        if (code !in 200..299) {
            throw IOException("HTTP $code subiendo ${payload.filename}: $respText")
        }

        val obj = JsonCodec.parseObject(respText)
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
            peerName = normalized,
            transport = transportFor(normalized),
            savedPath = file.sourceUri,
            previewBytes = preview,
            timestamp = NetworkHelpers.currentIsoUtc()
        )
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
            throw IOException("HTTP $code consultando outbox del servidor")
        }
        val obj = JsonCodec.parseObject(String(bytes, StandardCharsets.UTF_8))
        val items = obj.arrayOrNull("files")?.items.orEmpty()
        items.mapNotNull { entry ->
            val fileObj = entry as? JsonValue.Obj ?: return@mapNotNull null
            OutboxFileSummary(
                id = fileObj.stringOrNull("id") ?: return@mapNotNull null,
                filename = fileObj.stringOrNull("filename") ?: "archivo.bin",
                mimeType = fileObj.stringOrNull("mime_type") ?: "application/octet-stream",
                sizeBytes = fileObj.intOrNull("size_bytes") ?: 0,
                sha256 = fileObj.stringOrNull("sha256") ?: "",
                createdAt = fileObj.stringOrNull("created_at") ?: ""
            )
        }
    }

    override suspend fun downloadOutboxFile(
        baseUrl: String,
        item: OutboxFileSummary,
        targetDir: String,
        onProgress: (com.cremacloud.core.TransferSample) -> Unit
    ): TransferredFileRecord = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val conn = (URI.create("$normalized/api/v1/test-files/outbox/${item.id}").toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = "GET"
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            useCaches = false
        }
        val (code, bytes) = try {
            val status = conn.responseCode
            val bytes = if (status !in 200..299) ByteArray(0) else conn.inputStream.use { stream ->
                val total = conn.getHeaderField("Content-Length")?.toLongOrNull()?.takeIf { it > 0 }
                    ?: item.sizeBytes.toLong().takeIf { it > 0 }
                val meter = com.cremacloud.core.TransferMeter()
                val output = java.io.ByteArrayOutputStream()
                val buffer = ByteArray(64 * 1024)
                while (true) {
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
        if (code !in 200..299) {
            throw IOException("HTTP $code descargando ${item.filename}")
        }
        val actualSha = NetworkHelpers.sha256Hex(bytes)
        if (item.sha256.isNotBlank() && actualSha != item.sha256.lowercase()) {
            throw IOException("SHA-256 no coincide al descargar ${item.filename}")
        }

        val safeName = TestTransferServerStore.sanitizeFilename(item.filename)
        if (item.mimeType == LanSaveTree.MIME) {
            check(item.sha256.isNotBlank()) { "El respaldo de red no incluye SHA-256." }
            val transport = transportFor(normalized)
            val (backup, folder) = ReceivedBackups.receiveTree(
                safeName, bytes, normalized, transport.labelEs, item.createdAt, File(targetDir, "CreamCloud-Recibidos")
            )
            return@withContext TransferredFileRecord(
                id = item.id, filename = backup.name, mimeType = item.mimeType,
                sizeBytes = bytes.size, sha256 = actualSha, sha256Valid = true,
                direction = TransferDirection.DOWNLOADED_FROM_SERVER, peerName = normalized,
                transport = transport, savedPath = folder.absolutePath, storageCategory = SAVES_FOLDER, previewBytes = null,
                timestamp = NetworkHelpers.currentIsoUtc()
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
            timestamp = NetworkHelpers.currentIsoUtc()
        )
    }

    override suspend fun checkMutualVerification(baseUrl: String): MutualVerificationStatus =
        withContext(Dispatchers.IO) {
            val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
            val conn = (URI.create("$normalized/api/v1/verify-status").toURL().openConnection() as HttpURLConnection).apply {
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
                throw IOException("HTTP $code consultando estado de verificación")
            }
            val obj = JsonCodec.parseObject(String(bytes, StandardCharsets.UTF_8))
            MutualVerificationStatus(
                mutualVerified = obj.boolOrNull("mutual_verified") ?: false,
                serverName = obj.stringOrNull("server_name"),
                serverDeviceType = obj.stringOrNull("server_device_type"),
                dockProbe = com.cremacloud.core.DockProbePhase.entries.firstOrNull {
                    it.name == obj.stringOrNull("dock_probe_phase")
                }?.let { com.cremacloud.core.DockProbeStatus(it, obj.longOrNull("dock_probe_ms")?.takeIf { ms -> ms in 0L..60_000L }, obj.boolOrNull("dock_measure_here") == true, obj.stringOrNull("dock_request_id")) },
                closedByServer = obj.boolOrNull("closed_by_server") == true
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
