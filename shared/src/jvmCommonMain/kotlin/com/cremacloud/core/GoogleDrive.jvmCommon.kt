package com.cremacloud.core

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream
import java.io.File
import com.cremacloud.testtransfer.getClientDownloadsDirectory
import com.cremacloud.testtransfer.publishDownloadedFile
import com.cremacloud.testtransfer.saveDownloadedFileToConfiguredFolder
import okhttp3.MediaType.Companion.toMediaTypeOrNull
import okhttp3.MediaType
import okhttp3.OkHttpClient
import okhttp3.RequestBody
import okio.BufferedSink
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import java.util.concurrent.TimeUnit
import java.net.URLEncoder
import java.util.UUID
import com.cremacloud.testtransfer.LanSaveTree
import kotlinx.coroutines.NonCancellable

private const val DRIVE = "https://www.googleapis.com"

internal actual object GoogleDrive {
    private val client = OkHttpClient.Builder()
        .connectTimeout(15, TimeUnit.SECONDS)
        .readTimeout(30, TimeUnit.SECONDS)
        .writeTimeout(30, TimeUnit.SECONDS)
        .followRedirects(false)
        .followSslRedirects(false)
        .retryOnConnectionFailure(false)
        .build()

    actual suspend fun prepareAccount(token: String): DriveAccount {
        val user = json(get("$DRIVE/drive/v3/about?fields=user(emailAddress)", token))
        val email = checkNotNull(user.objOrNull("user")?.stringOrNull("emailAddress")) {
            "Google Drive no devolvió el correo de la cuenta."
        }
        val query = "'root' in parents and trashed = false and name = 'CreamCloud' and " +
            "mimeType = 'application/vnd.google-apps.folder'"
        val existing = json(get("$DRIVE/drive/v3/files?q=${encode(query)}" +
            "&fields=files(id)&pageSize=1&orderBy=createdTime", token))
        val folder = existing.arrayOrNull("files")?.items?.firstOrNull() as? JsonValue.Obj
        val folderId = folder?.string("id") ?: run {
            val metadata = jsonObjectOf(
                "name" to "CreamCloud",
                "mimeType" to "application/vnd.google-apps.folder"
            )
            val payload = JsonCodec.stringify(metadata).encodeToByteArray()
            val created = checked(request("$DRIVE/drive/v3/files?fields=id", token,
                "application/json; charset=UTF-8", payload))
            json(created).string("id")
        }
        return DriveAccount(email, folderId)
    }

    actual suspend fun list(token: String, folderId: String): List<DriveFile> {
        check(folderId.matches(Regex("[a-zA-Z0-9_-]+"))) { "La carpeta de Google Drive no es válida." }
        val query = "'$folderId' in parents and trashed = false"
        val files = mutableListOf<DriveFile>()
        var page: String? = null
        do {
            val next = page?.let { "&pageToken=${encode(it)}" }.orEmpty()
            val fields = "nextPageToken,files(id,name,mimeType,createdTime,description,appProperties,capabilities(canDownload,canRename,canModifyContent,canTrash))"
            val result = json(get("$DRIVE/drive/v3/files?q=${encode(query)}" +
                "&fields=${encode(fields)}&orderBy=folder,name_natural&pageSize=100$next", token))
            result.arrayOrNull("files")?.items.orEmpty().forEach {
                val file = it as JsonValue.Obj
                val capabilities = file.objOrNull("capabilities")
                val properties = file.objOrNull("appProperties")
                val kind = properties?.stringOrNull("kind")
                if (kind == "pending") return@forEach
                files += DriveFile(
                    id = file.string("id"),
                    name = file.string("name"),
                    mimeType = file.string("mimeType"),
                    canDownload = capabilities?.boolOrNull("canDownload") == true,
                    canRename = capabilities?.boolOrNull("canRename") == true,
                    canModifyContent = capabilities?.boolOrNull("canModifyContent") == true,
                    canTrash = capabilities?.boolOrNull("canTrash") == true,
                    uploadedFrom = file.objOrNull("appProperties")?.stringOrNull("uploadedFrom"),
                    uploadedAt = file.objOrNull("appProperties")?.stringOrNull("uploadedAt")
                        ?: file.stringOrNull("createdTime"),
                    kind = kind,
                    note = file.stringOrNull("description")?.takeIf { it.isNotBlank() }
                )
            }
            page = result.stringOrNull("nextPageToken")
        } while (!page.isNullOrEmpty())
        return files
    }

    actual suspend fun upload(
        token: String, folderId: String, name: String, mimeType: String, bytes: ByteArray,
        deviceName: String, uploadedAt: String, onProgress: (Float) -> Unit
    ) {
        val media = safeMime(mimeType)
        val metadata = jsonObjectOf(
            "name" to name, "mimeType" to media, "parents" to listOf(folderId),
            "appProperties" to mapOf("uploadedFrom" to deviceName.take(24), "uploadedAt" to uploadedAt)
        )
        writeMedia("$DRIVE/upload/drive/v3/files", token, "POST", metadata, media, bytes, onProgress)
    }

    actual suspend fun placeSaveFolder(token: String, parent: String, name: String, titleId: String,
                                       device: String, timestamp: String, bytes: ByteArray, note: String?): String {
        val entries = LanSaveTree.decode(LanSaveTree.fromZip(bytes))
        val properties = mapOf("kind" to "pending", "titleId" to titleId,
            "uploadedFrom" to device.take(24), "uploadedAt" to timestamp)
        suspend fun create(parentId: String, name: String, props: Map<String, String>? = null): String {
            val metadata = if (props == null)
                jsonObjectOf("name" to name, "mimeType" to DRIVE_FOLDER_MIME, "parents" to listOf(parentId))
            else jsonObjectOf("name" to name, "mimeType" to DRIVE_FOLDER_MIME, "parents" to listOf(parentId),
                "appProperties" to props)
            return writeMetadata("$DRIVE/drive/v3/files", token, "POST", metadata).string("id")
        }
        val root = create(parent, ".Subiendo-${UUID.randomUUID()}", properties)
        val folders = mutableMapOf("" to root)
        try {
            for (entry in entries) {
                val segments = entry.path.split('/')
                val depth = if (entry.directory) segments.size else segments.size - 1
                var parentId = root
                var relative = ""
                for (i in 0 until depth) {
                    relative += "/${segments[i]}"
                    parentId = folders[relative] ?: create(parentId, segments[i]).also { folders[relative] = it }
                }
                if (!entry.directory) {
                    val data = entry.bytes.copyOfRange(entry.offset, entry.offset + entry.size)
                    upload(token, parentId, segments.last(), "application/octet-stream", data, device, timestamp) {}
                }
            }
            writeMetadata("$DRIVE/drive/v3/files/${encode(root)}", token, "PATCH",
                jsonObjectOf("name" to name, "appProperties" to (properties + ("kind" to "save")),
                    "description" to note.orEmpty()))
            return root
        } catch (e: Exception) {
            withContext(NonCancellable) { runCatching { trash(token, root) } }
            throw e
        }
    }

    actual suspend fun fetchSaveFolder(token: String, folderId: String): ByteArray {
        val entries = arrayListOf<LanSaveTree.Entry>()
        val paths = hashSetOf<String>()
        var bytes = 0L
        suspend fun fetch(id: String, prefix: String, depth: Int) {
            check(depth <= 32 && paths.add(id)) { "La estructura del respaldo no es válida." }
            for (file in list(token, id)) {
                check(file.name.isNotEmpty() && file.name !in listOf(".", "..") && file.name.none { it in "/\\:" || it.isISOControl() })
                check(entries.size < LanSaveTree.MAX_ENTRIES)
                val path = prefix + file.name
                if (file.isFolder) {
                    if (LanSaveTree.savePath.matches(path)) entries += LanSaveTree.Entry(path, true, ByteArray(0), 0, 0)
                    fetch(file.id, "$path/", depth + 1)
                } else {
                    check(LanSaveTree.savePath.matches(path)) { "El respaldo contiene un archivo fuera de la estructura Wii U." }
                    val data = download(token, file.id)
                    bytes += data.size
                    check(bytes <= LanSaveTree.MAX_BYTES)
                    entries += LanSaveTree.Entry(path, false, data, 0, data.size)
                }
            }
        }
        fetch(folderId, "", 0)
        return LanSaveTree.encode(entries)
    }

    actual fun formatUploadTime(timestamp: String): String = runCatching {
        DateTimeFormatter.ofPattern("dd/MM/yyyy · HH:mm").withZone(ZoneId.systemDefault())
            .format(Instant.parse(timestamp))
    }.getOrDefault(timestamp)

    actual suspend fun createFolder(token: String, parentId: String, name: String) {
        writeMetadata("$DRIVE/drive/v3/files", token, "POST",
            jsonObjectOf("name" to name, "mimeType" to DRIVE_FOLDER_MIME, "parents" to listOf(parentId)))
    }

    actual suspend fun rename(token: String, id: String, name: String) {
        writeMetadata("$DRIVE/drive/v3/files/${encode(id)}", token, "PATCH", jsonObjectOf("name" to name))
    }

    actual suspend fun replace(token: String, id: String, mimeType: String, bytes: ByteArray) {
        val media = safeMime(mimeType)
        writeMedia("$DRIVE/upload/drive/v3/files/${encode(id)}", token, "PATCH",
            jsonObjectOf("mimeType" to media), media, bytes)
    }

    actual suspend fun trash(token: String, id: String) {
        writeMetadata("$DRIVE/drive/v3/files/${encode(id)}", token, "PATCH", jsonObjectOf("trashed" to true))
    }

    private suspend fun writeMetadata(url: String, token: String, method: String, metadata: JsonValue.Obj): JsonValue.Obj =
        json(checked(request("$url?fields=id", token, "application/json; charset=UTF-8",
            JsonCodec.stringify(metadata).encodeToByteArray(), method = method)))

    private suspend fun writeMedia(
        url: String, token: String, method: String, metadata: JsonValue.Obj, media: String, bytes: ByteArray,
        onProgress: (Float) -> Unit = {}
    ) {
        check(bytes.size <= MAX_DRIVE_FILE_BYTES) { "El archivo supera los 32 MiB." }
        val boundary = UUID.randomUUID().toString()
        val header = "--$boundary\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n" +
            "${JsonCodec.stringify(metadata)}\r\n--$boundary\r\nContent-Type: $media\r\n\r\n"
        val prefix = header.encodeToByteArray()
        val suffix = "\r\n--$boundary--\r\n".encodeToByteArray()
        val body = object : RequestBody() {
            override fun contentType(): MediaType? = "multipart/related; boundary=$boundary".toMediaTypeOrNull()
            override fun contentLength(): Long = prefix.size.toLong() + bytes.size + suffix.size

            override fun writeTo(sink: BufferedSink) {
                sink.write(prefix)
                var sent = 0
                var reportedPercent = 0
                while (sent < bytes.size) {
                    val count = minOf(64 * 1024, bytes.size - sent)
                    sink.write(bytes, sent, count)
                    sent += count
                    val percent = sent * 100L / bytes.size
                    if (percent > reportedPercent) {
                        reportedPercent = percent.toInt()
                        onProgress(sent.toFloat() / bytes.size)
                    }
                }
                sink.write(suffix)
                if (bytes.isEmpty()) onProgress(1f)
            }
        }
        checked(request("$url?uploadType=multipart&fields=id", token, method = method, streamingBody = body))
    }

    private fun safeMime(mimeType: String): String =
        mimeType.takeIf { it.matches(Regex("[a-zA-Z0-9!#$&^_.+-]+/[a-zA-Z0-9!#$&^_.+-]+")) }
            ?: "application/octet-stream"

    actual suspend fun saveFile(name: String, mimeType: String, bytes: ByteArray): String = withContext(Dispatchers.IO) {
        val stem = name.substringBeforeLast('.').replace(Regex("[^a-zA-Z0-9_-]"), "_").take(80)
        val extension = name.substringAfterLast('.', "").takeIf { it.matches(Regex("[A-Za-z0-9]{1,12}")) }
        val safeName = "${stem.ifBlank { "archivo" }}-${UUID.randomUUID()}" +
            extension?.let { ".$it" }.orEmpty()
        val mime = safeMime(mimeType)
        saveDownloadedFileToConfiguredFolder(bytes, safeName, mime) ?: run {
            val folder = File(getClientDownloadsDirectory(), "Drive")
            check(folder.isDirectory || folder.mkdirs()) { "No se pudo crear la carpeta de descargas." }
            val file = File(folder, safeName)
            try {
                file.writeBytes(bytes)
                publishDownloadedFile(file.absolutePath, safeName, mime)?.also { file.delete() }
                    ?: file.absolutePath
            } catch (failure: Exception) {
                file.delete()
                throw failure
            }
        }
    }

    actual suspend fun download(token: String, id: String, onProgress: (TransferSample) -> Unit): ByteArray =
        checked(request("$DRIVE/drive/v3/files/${encode(id)}?alt=media", token,
            limit = MAX_DRIVE_FILE_BYTES, onDownloadProgress = onProgress))

    private suspend fun get(url: String, token: String, limit: Int = 1024 * 1024): ByteArray =
        checked(request(url, token = token, limit = limit))

    private fun json(bytes: ByteArray) = JsonCodec.parseObject(bytes.decodeToString())
    private fun encode(value: String) = URLEncoder.encode(value, "UTF-8")

    private fun checked(response: Pair<Int, ByteArray>): ByteArray {
        val (status, data) = response
        if (status in 200..299) return data
        val errorResponse = runCatching { json(data).objOrNull("error") }.getOrNull()
        val reasons = listOf("errors", "details").flatMap { field ->
            errorResponse?.arrayOrNull(field)?.items.orEmpty().mapNotNull { item ->
                (item as? JsonValue.Obj)?.stringOrNull("reason")
            }
        }
        val explanation = when {
            status == 401 -> "La autorización caducó. Vuelve a vincular la cuenta."
            reasons.any { it in setOf("accessNotConfigured", "SERVICE_DISABLED", "API_DISABLED") } ->
                "Habilita Google Drive API en el proyecto de Google Cloud del cliente OAuth."
            reasons.any { it in setOf("insufficientPermissions", "ACCESS_TOKEN_SCOPE_INSUFFICIENT") } ->
                "La cuenta no concedió el permiso para los archivos de Cream Cloud. Vuelve a vincularla y acepta el permiso de Drive."
            reasons.any { it in setOf("domainPolicy", "ORG_RESTRICTION_VIOLATION") } ->
                "La organización de esta cuenta bloquea el acceso de Cream Cloud. Prueba con una cuenta personal autorizada."
            "storageQuotaExceeded" in reasons -> "La cuenta de Google Drive se quedó sin espacio."
            "insufficientFilePermissions" in reasons -> "La cuenta no tiene acceso a esta carpeta o archivo de Drive."
            reasons.any { it in setOf("rateLimitExceeded", "userRateLimitExceeded", "RATE_LIMIT_EXCEEDED") } ->
                "Google Drive alcanzó temporalmente el límite de solicitudes. Intenta de nuevo más tarde."
            else -> {
                val code = reasons.firstOrNull { it.matches(Regex("[A-Za-z_]{1,80}")) }
                if (code == null) "Google rechazó la solicitud." else "Google rechazó la solicitud ($code)."
            }
        }
        error("Google Drive (HTTP $status). $explanation")
    }

    private suspend fun request(
        url: String,
        token: String,
        contentType: String? = null,
        body: ByteArray? = null,
        limit: Int = 1024 * 1024,
        method: String = if (body == null) "GET" else "POST",
        streamingBody: RequestBody? = null,
        onDownloadProgress: ((TransferSample) -> Unit)? = null
    ): Pair<Int, ByteArray> = withContext(Dispatchers.IO) {
        val request = Request.Builder().url(url)
            .header("Authorization", "Bearer $token")
            .method(method, streamingBody ?: body?.toRequestBody(contentType?.toMediaTypeOrNull()))
            .build()
        client.newCall(request).execute().use { response ->
            val output = ByteArrayOutputStream()
            val downloadTotal = response.body?.contentLength()?.takeIf { it > 0 }
            val measure = if (onDownloadProgress != null && response.isSuccessful) TransferMeter() else null
            response.body?.byteStream()?.let { stream ->
                val buffer = ByteArray(8192)
                var count = stream.read(buffer)
                while (count != -1) {
                    check(output.size() + count <= limit) { "La respuesta supera el tamaño permitido." }
                    output.write(buffer, 0, count)
                    measure?.sample(output.size().toLong(), downloadTotal)?.let { onDownloadProgress?.invoke(it) }
                    count = stream.read(buffer)
                }
            }
            measure?.sample(output.size().toLong(), downloadTotal, force = true)?.let { onDownloadProgress?.invoke(it) }
            response.code to output.toByteArray()
        }
    }
}
