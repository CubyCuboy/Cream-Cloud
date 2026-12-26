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
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import okhttp3.RequestBody.Companion.toRequestBody
import java.util.concurrent.TimeUnit
import java.net.URLEncoder
import java.util.UUID
import com.cremacloud.testtransfer.LanSaveTree
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.CancellationException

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
        val user = json(get("$DRIVE/drive/v3/about?fields=user(emailAddress,displayName,photoLink)", token))
        val email = checkNotNull(user.objOrNull("user")?.stringOrNull("emailAddress")) {
            tr("core_drive_account_email")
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
        val info = user.objOrNull("user")
        return DriveAccount(email, folderId, info?.stringOrNull("displayName")?.take(128),
            info?.stringOrNull("photoLink")?.takeIf { safePhotoUrl(it) })
    }

    actual suspend fun refreshProfile(token:String,account:DriveAccount):DriveAccount {
        val info=json(get("$DRIVE/drive/v3/about?fields=user(emailAddress,displayName,photoLink)",token)).objOrNull("user")
            ?: return account
        check(info.stringOrNull("emailAddress")?.equals(account.email,true)==true) { tr("drive5_trash_changed") }
        return account.copy(displayName=info.stringOrNull("displayName")?.take(128),
            photoUrl=info.stringOrNull("photoLink")?.takeIf(::safePhotoUrl))
    }

    private fun safePhotoUrl(value: String): Boolean {
        val url = value.takeIf { it.length <= 2048 }?.toHttpUrlOrNull() ?: return false
        return url.isHttps && url.port == 443 && url.username.isEmpty() && url.password.isEmpty() &&
            (url.host == "googleusercontent.com" || url.host.endsWith(".googleusercontent.com"))
    }
    private val photos = LinkedHashMap<String, ByteArray>()
    actual suspend fun profilePhoto(account: DriveAccount): ByteArray? = withContext(Dispatchers.IO) {
        val url = account.photoUrl?.takeIf(::safePhotoUrl) ?: return@withContext null
        val key = "${account.email}|${account.folderId}|$url"
        synchronized(photos) { photos[key] }?.let { return@withContext it }
        try {
            // The photo link is public to the authorized user; never attach OAuth to a CDN.
            val req = Request.Builder().url(url).build()
            client.newCall(req).execute().use { r ->
                if (!r.isSuccessful || r.body?.contentType()?.type != "image") return@withContext null
                val body = r.body ?: return@withContext null
                val limit = 512 * 1024
                if (body.contentLength() > limit) return@withContext null
                val buffer = ByteArray(8192)
                val bytes = ByteArrayOutputStream()
                body.byteStream().use { stream ->
                    while (true) {
                        val count = stream.read(buffer)
                        if (count < 0) break
                        if (bytes.size()+count > limit) return@withContext null
                        bytes.write(buffer,0,count)
                    }
                }
                val data = bytes.toByteArray()
                if (data.isEmpty()) return@withContext null
                synchronized(photos) {
                    photos[key] = data
                    if (photos.size > 6) photos.remove(photos.keys.first())
                }
                data
            }
        } catch (c: CancellationException) { throw c }
        catch (_: Exception) { null }
    }

    actual suspend fun folderSize(token: String, folderId: String): DriveFolderSize =
        scanDriveFolderSize(folderId) { id, page ->
            val query = "'$id' in parents and trashed = false"
            val fields = "nextPageToken,incompleteSearch,files(id,mimeType,size)"
            val next = page?.let { "&pageToken=${encode(it)}" }.orEmpty()
            val obj = json(get("$DRIVE/drive/v3/files?q=${encode(query)}&fields=${encode(fields)}&pageSize=100$next", token))
            val rows=obj.arrayOrNull("files")?.items ?: emptyList()
            val parsed=rows.mapNotNull {
                val f = it as? JsonValue.Obj ?: return@mapNotNull null
                val ident = f.stringOrNull("id") ?: return@mapNotNull null
                DriveSizeEntry(ident, f.stringOrNull("mimeType") == DRIVE_FOLDER_MIME,
                    f.stringOrNull("size")?.toLongOrNull()?.takeIf { size -> size >= 0 })
            }
            DriveSizePage(parsed, obj.stringOrNull("nextPageToken"),
                obj.boolOrNull("incompleteSearch") != true && rows.size == parsed.size && obj.arrayOrNull("files") != null)
        }

    actual suspend fun list(token: String, folderId: String): List<DriveFile> {
        val raw = listEntries(token, folderId)
        // Limit supplementary calls for older/cross-client folders without appProperties.
        var budget = 16
        var failed = false
        return raw.map { file ->
            if (!failed && budget > 0 && file.isFolder &&
                (file.kind == "account" || file.kind == null || file.uploadedAt == null || file.uploadedFrom == null)) {
                budget--
                try {
                    hydrateMetadata(token, file)
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (_: Exception) {
                    failed = true
                    file
                }
            } else file
        }
    }

    actual suspend fun readMetadata(token: String, file: DriveFile): DriveFile = try {
        hydrateMetadata(token, file)
    } catch (cancelled: CancellationException) {
        throw cancelled
    } catch (_: Exception) {
        file
    }

    private suspend fun hydrateMetadata(token: String, file: DriveFile): DriveFile {
        if (!file.isFolder) return file
        check(file.id.matches(Regex("[a-zA-Z0-9_-]+")))
        val query = "'${file.id}' in parents and trashed = false and name = '$DRIVE_PRIVATE_METADATA'"
        val fields = "nextPageToken,files(id,name,mimeType,size,description,capabilities(canDownload))"
        val listing = json(get("$DRIVE/drive/v3/files?q=${encode(query)}&fields=${encode(fields)}&pageSize=2", token))
        if (!listing.stringOrNull("nextPageToken").isNullOrEmpty()) return file
        val marker = listing.arrayOrNull("files")?.items?.singleOrNull() as? JsonValue.Obj ?: return file
        if (marker.stringOrNull("name") != DRIVE_PRIVATE_METADATA ||
            marker.stringOrNull("mimeType") != "text/plain" ||
            marker.objOrNull("capabilities")?.boolOrNull("canDownload") != true) return file
        val length = marker.stringOrNull("size")?.toLongOrNull() ?: return file
        if (length !in 1L..DRIVE_RECORD_LIMIT.toLong()) return file
        val id = marker.stringOrNull("id")?.takeIf { it.matches(Regex("[a-zA-Z0-9_-]+")) } ?: return file
        val bytes = checked(request("$DRIVE/drive/v3/files/${encode(id)}?alt=media", token, limit = DRIVE_RECORD_LIMIT))
        val decoded = DriveCloudRecord.decode(bytes) ?: return file
        val record = decoded.copy(miiAvatar = decoded.miiAvatar?.let {
            if (it.high == null) withHighMiiDescription(it,marker.stringOrNull("description")) else it
        })
        if (record.kind == "pending") return file
        return file.withCloudRecord(record)
    }

    private suspend fun listEntries(token: String, folderId: String, hidePending: Boolean = true): List<DriveFile> {
        check(folderId.matches(Regex("[a-zA-Z0-9_-]+"))) { tr("core_drive_invalid_folder") }
        val query = "'$folderId' in parents and trashed = false"
        val files = mutableListOf<DriveFile>()
        var page: String? = null
        do {
            val next = page?.let { "&pageToken=${encode(it)}" }.orEmpty()
            val fields = "nextPageToken,files(id,name,mimeType,size,createdTime,modifiedTime,description,appProperties,capabilities(canDownload,canRename,canModifyContent,canTrash))"
            val result = json(get("$DRIVE/drive/v3/files?q=${encode(query)}" +
                "&fields=${encode(fields)}&orderBy=folder,name_natural&pageSize=100$next", token))
            result.arrayOrNull("files")?.items.orEmpty().forEach {
                val file = it as JsonValue.Obj
                val capabilities = file.objOrNull("capabilities")
                val record = DriveCloudRecord.parseDetails(file.objOrNull("appProperties"))
                val name = file.string("name")
                val mime = file.string("mimeType")
                if (reservedDriveRecord(name) || (hidePending && (record.kind == "pending" ||
                    (mime == DRIVE_FOLDER_MIME && name.startsWith(".Subiendo-"))))) return@forEach
                val actualBytes = file.stringOrNull("size")?.toLongOrNull()?.takeIf { it >= 0 }
                files += DriveFile(
                    id = file.string("id"),
                    name = name,
                    mimeType = mime,
                    canDownload = capabilities?.boolOrNull("canDownload") == true,
                    canRename = capabilities?.boolOrNull("canRename") == true,
                    canModifyContent = capabilities?.boolOrNull("canModifyContent") == true,
                    canTrash = capabilities?.boolOrNull("canTrash") == true,
                    uploadedFrom = record.uploadedFrom,
                    uploadedAt = record.uploadedAt,
                    kind = record.kind,
                    note = file.stringOrNull("description")?.takeIf { it.isNotBlank() },
                    sizeBytes = if (mime == DRIVE_FOLDER_MIME) record.sizeBytes ?: actualBytes else actualBytes ?: record.sizeBytes,
                    modifiedAt = file.stringOrNull("modifiedTime"),
                    updatedAt = record.updatedAt,
                    updatedFrom = record.updatedFrom,
                    driveCreatedAt = file.stringOrNull("createdTime"),
                    titleId = record.titleId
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
        check(!reservedDriveRecord(name)) { tr("core_drive_reserved_record") }
        val media = safeMime(mimeType)
        val metadata = jsonObjectOf(
            "name" to name, "mimeType" to media, "parents" to listOf(folderId),
            "appProperties" to mapOf("uploadedFrom" to deviceName.take(24), "uploadedAt" to uploadedAt,
                "sizeBytes" to bytes.size.toString())
        )
        writeMedia("$DRIVE/upload/drive/v3/files", token, "POST", metadata, media, bytes, onProgress)
    }

    actual suspend fun placeAccountFolder(token:String,parent:String,name:String,device:String,timestamp:String,
        bytes:ByteArray,onProgress:(Float)->Unit):String {
        check(bytes.size in 1..MAX_DRIVE_FILE_BYTES && AccountBackups.isTransferAccountZip(bytes)) {
            tr("core_account_zip_missing")
        }
        val label=name.removeSuffix(".zip").removeSuffix(".ZIP").trim().take(100)
        require(label.isNotBlank()&&!reservedDriveRecord(label)&&label.none { it in "/\\:" || it.isISOControl() })
        val avatar=withContext(Dispatchers.IO) { AccountBackups.avatarFromAccountBytes(bytes) }
        val properties=mapOf("kind" to "account","uploadedFrom" to device.take(24),
            "uploadedAt" to timestamp,"sizeBytes" to bytes.size.toString())
        val folder=writeMetadata("$DRIVE/drive/v3/files",token,"POST",
            jsonObjectOf("name" to ".Subiendo-${UUID.randomUUID()}","mimeType" to DRIVE_FOLDER_MIME,
                "parents" to listOf(parent),"appProperties" to (properties+("kind" to "pending"))))
        val id=folder.string("id")
        try {
            upload(token,id,"Online.zip","application/zip",bytes,device,timestamp,onProgress)
            writeFolderMetadataText(token,id,properties,avatar)
        } catch (failure:Exception) {
            withContext(NonCancellable) { runCatching { trash(token,id) } }
            throw failure
        }
        writeMetadata("$DRIVE/drive/v3/files/${encode(id)}",token,"PATCH",
            jsonObjectOf("name" to label,"appProperties" to properties))
        return id
    }

    actual suspend fun placeSaveFolder(token: String, parent: String, name: String, titleId: String,
                                       device: String, timestamp: String, bytes: ByteArray, note: String?, previous: DriveFile?): String {
        check(!reservedDriveRecord(name)) { tr("core_drive_reserved_record") }
        val entries = LanSaveTree.decode(LanSaveTree.fromZip(bytes))
        val original = previous?.let { readMetadata(token, it) }
        val properties = buildMap {
            put("kind", "pending")
            put("titleId", titleId)
            if (previous == null) {
                put("uploadedFrom", device.take(24))
                put("uploadedAt", timestamp)
            } else {
                original?.uploadedFrom?.let { put("uploadedFrom", it) }
                (original?.uploadedAt ?: original?.driveCreatedAt)?.let { put("uploadedAt", it) }
                put("updatedAt", timestamp)
                put("updatedFrom", device.take(24))
            }
            put("sizeBytes", entries.sumOf { if (it.directory) 0L else it.size.toLong() }.toString())
        }
        suspend fun create(parentId: String, name: String, props: Map<String, String>? = null): String {
            val metadata = if (props == null)
                jsonObjectOf("name" to name, "mimeType" to DRIVE_FOLDER_MIME, "parents" to listOf(parentId))
            else jsonObjectOf("name" to name, "mimeType" to DRIVE_FOLDER_MIME, "parents" to listOf(parentId),
                "appProperties" to props)
            return writeMetadata("$DRIVE/drive/v3/files", token, "POST", metadata).string("id")
        }
        val root = create(parent, ".Subiendo-${UUID.randomUUID()}", properties)
        val folders = mutableMapOf("" to root)
        var publishing = false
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
            writeFolderMetadataText(token, root, properties + ("kind" to "save"))
            publishing = true
            writeMetadata("$DRIVE/drive/v3/files/${encode(root)}", token, "PATCH",
                jsonObjectOf("name" to name, "appProperties" to (properties + ("kind" to "save")),
                    "description" to note.orEmpty()))
            return root
        } catch (e: Exception) {
            // Never trash the replacement if the publication request may already have committed.
            if (!publishing) withContext(NonCancellable) { runCatching { trash(token, root) } }
            throw e
        }
    }

    actual suspend fun fetchSaveFolder(token: String, folderId: String): ByteArray {
        val entries = arrayListOf<LanSaveTree.Entry>()
        val paths = hashSetOf<String>()
        var bytes = 0L
        suspend fun fetch(id: String, prefix: String, depth: Int) {
            check(depth <= 32 && paths.add(id)) { tr("core_drive_invalid_backup_structure") }
            for (file in listEntries(token, id, hidePending = false)) {
                check(file.name.isNotEmpty() && file.name !in listOf(".", "..") && file.name.none { it in "/\\:" || it.isISOControl() })
                check(entries.size < LanSaveTree.MAX_ENTRIES)
                val path = prefix + file.name
                if (file.isFolder) {
                    if (LanSaveTree.savePath.matches(path)) entries += LanSaveTree.Entry(path, true, ByteArray(0), 0, 0)
                    fetch(file.id, "$path/", depth + 1)
                } else {
                    check(LanSaveTree.savePath.matches(path)) { tr("core_drive_file_outside_wiiu") }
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

    actual suspend fun createFolder(token: String, parentId: String, name: String, deviceName: String) {
        check(!reservedDriveRecord(name)) { tr("core_drive_reserved_record") }
        val properties = mapOf("kind" to "folder", "uploadedFrom" to deviceName.take(24),
            "uploadedAt" to Instant.now().toString())
        val folder = writeMetadata("$DRIVE/drive/v3/files", token, "POST",
            jsonObjectOf("name" to ".Subiendo-${UUID.randomUUID()}", "mimeType" to DRIVE_FOLDER_MIME,
                "parents" to listOf(parentId), "appProperties" to (properties + ("kind" to "pending"))))
        val id = folder.string("id")
        try {
            writeFolderMetadataText(token, id, properties)
        } catch (failure: Exception) {
            withContext(NonCancellable) { runCatching { trash(token, id) } }
            throw failure
        }
        // Publication may have succeeded even if its response is lost.
        writeMetadata("$DRIVE/drive/v3/files/${encode(id)}", token, "PATCH",
            jsonObjectOf("name" to name, "appProperties" to properties))
    }

    private suspend fun writeFolderMetadataText(token: String, folderId: String, properties: Map<String, String>,
                                                avatar: DriveMiiAvatar? = null) {
        val base = jsonObjectOf("name" to DRIVE_PRIVATE_METADATA, "mimeType" to "text/plain",
            "parents" to listOf(folderId), "appProperties" to mapOf("kind" to DRIVE_PRIVATE_METADATA_KIND))
        val extra = highMiiDescription(avatar)
        val metadata = if (extra == null) base else JsonValue.Obj(base.entries + ("description" to JsonValue.Str(extra)))
        val payload = DriveCloudRecord.encode(properties,avatar)
        writeMedia("$DRIVE/upload/drive/v3/files", token, "POST", metadata, "text/plain", payload)
    }

    actual suspend fun rename(token: String, id: String, name: String) {
        check(!reservedDriveRecord(name)) { tr("core_drive_reserved_record") }
        writeMetadata("$DRIVE/drive/v3/files/${encode(id)}", token, "PATCH", jsonObjectOf("name" to name))
    }

    actual suspend fun replace(token: String, file: DriveFile, mimeType: String, bytes: ByteArray, updatedAt: String, deviceName: String) {
        check(!file.isFolder && !reservedDriveRecord(file.name)) { tr("core_drive_replace_record") }
        val media = safeMime(mimeType)
        val properties = file.cloudRecord().copy(
            updatedAt = updatedAt, updatedFrom = deviceName.take(24), sizeBytes = bytes.size.toLong()
        ).properties()
        writeMedia("$DRIVE/upload/drive/v3/files/${encode(file.id)}", token, "PATCH",
            jsonObjectOf("mimeType" to media, "appProperties" to properties), media, bytes)
    }

    actual suspend fun trash(token: String, id: String) {
        require(id.matches(Regex("[A-Za-z0-9_-]{1,160}")))
        val base = "$DRIVE/drive/v3/files/${encode(id)}"
        val preflight = try { json(get("$base?fields=id,trashed,capabilities(canTrash)", token)) }
            catch (c: CancellationException) { throw c }
            catch (e: Exception) { error(tr("drive5_trash_preflight", e.message.orEmpty())) }
        check(preflight.stringOrNull("id") == id) { tr("drive5_trash_receipt") }
        if (preflight.boolOrNull("trashed") == true) return
        check(preflight.objOrNull("capabilities")?.boolOrNull("canTrash") == true) { tr("drive5_trash_denied") }
        // Exactly one authorized PATCH. A lost/invalid receipt is checked read-only, never retried blindly.
        try {
            val raw = checked(request("$base?fields=id,trashed", token, "application/json; charset=UTF-8",
                JsonCodec.stringify(jsonObjectOf("trashed" to true)).encodeToByteArray(), method="PATCH"))
            val receipt = runCatching { json(raw) }.getOrNull()
            if (receipt?.stringOrNull("id") == id && receipt.boolOrNull("trashed") == true) return
        } catch (c: CancellationException) { throw c }
          catch (e: IllegalStateException) { error(tr("drive5_trash_patch", e.message.orEmpty())) }
          catch (_: Exception) { /* ambiguous transport outcome, verify once */ }
        val receipt = try { json(get("$base?fields=id,trashed", token)) }
            catch (c: CancellationException) { throw c }
            catch (_: Exception) { error(tr("drive5_trash_receipt")) }
        check(receipt.stringOrNull("id") == id && receipt.boolOrNull("trashed") == true) { tr("drive5_trash_receipt") }
    }

    private suspend fun writeMetadata(url: String, token: String, method: String, metadata: JsonValue.Obj): JsonValue.Obj =
        json(checked(request("$url?fields=id", token, "application/json; charset=UTF-8",
            JsonCodec.stringify(metadata).encodeToByteArray(), method = method)))

    private suspend fun writeMedia(
        url: String, token: String, method: String, metadata: JsonValue.Obj, media: String, bytes: ByteArray,
        onProgress: (Float) -> Unit = {}
    ) {
        check(bytes.size <= MAX_DRIVE_FILE_BYTES) { tr("core_drive_file_over_32") }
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
        val category = debugReportDay(name,bytes)?.let { "Debug/$it" }
        val filename = if(category==null) safeName else name
        saveDownloadedFileToConfiguredFolder(bytes, filename, mime, category) ?: run {
            val folder = File(getClientDownloadsDirectory(), category ?: "Drive")
            check(folder.isDirectory || folder.mkdirs()) { tr("core_download_folder_failed") }
            val file = File(folder, filename).let { if(category!=null && it.exists()) File(folder,safeName) else it }
            try {
                file.writeBytes(bytes)
                publishDownloadedFile(file.absolutePath, filename, mime, category)?.also { file.delete() }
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
            status == 401 -> tr("core_drive_auth_expired")
            reasons.any { it in setOf("accessNotConfigured", "SERVICE_DISABLED", "API_DISABLED") } ->
                tr("core_drive_api_enable")
            reasons.any { it in setOf("insufficientPermissions", "ACCESS_TOKEN_SCOPE_INSUFFICIENT") } ->
                tr("core_drive_permission_missing")
            reasons.any { it in setOf("domainPolicy", "ORG_RESTRICTION_VIOLATION") } ->
                tr("core_drive_organization_block")
            "storageQuotaExceeded" in reasons -> tr("core_drive_out_of_space")
            "insufficientFilePermissions" in reasons -> tr("core_drive_folder_permission")
            reasons.any { it in setOf("rateLimitExceeded", "userRateLimitExceeded", "RATE_LIMIT_EXCEEDED") } ->
                tr("core_drive_request_limit")
            else -> {
                val code = reasons.firstOrNull { it.matches(Regex("[A-Za-z_]{1,80}")) }
                if (code == null) tr("core_drive_rejected") else tr("core_drive_rejected_code", code)
            }
        }
        error(tr("core_drive_http", status, explanation))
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
                    check(output.size() + count <= limit) { tr("core_response_size_limit") }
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


internal data class DriveSizeEntry(val id: String, val folder: Boolean, val bytes: Long?)
internal data class DriveSizePage(val entries: List<DriveSizeEntry>, val next: String?, val complete: Boolean = true)
internal suspend fun scanDriveFolderSize(root: String,
    list: suspend (String, String?) -> DriveSizePage): DriveFolderSize {
    var bytes = 0L
    var complete = true
    var pages = 0
    val seen = mutableSetOf(root)
    val folders = ArrayDeque<Pair<String, Int>>()
    if (!root.matches(Regex("[A-Za-z0-9_-]{1,160}"))) return DriveFolderSize(0,false)
    folders.add(root to 0)
    while (folders.isNotEmpty()) {
        currentCoroutineContext().ensureActive()
        val (id, depth) = folders.removeFirst()
        if (depth > 48 || pages >= 200 || seen.size >= 20_000) return DriveFolderSize(bytes,false)
        var next: String? = null
        val pageTokens = mutableSetOf<String>()
        do {
            if (++pages > 200) return DriveFolderSize(bytes,false)
            val page = try { list(id,next) }
                catch (c: CancellationException) { throw c }
                catch (_: Exception) { complete = false; break }
            if (!page.complete) complete = false
            for (entry in page.entries) {
                if (!entry.id.matches(Regex("[A-Za-z0-9_-]{1,160}"))) { complete = false; continue }
                if (!seen.add(entry.id)) continue
                if (seen.size >= 20_000) return DriveFolderSize(bytes,false)
                if (entry.folder) folders.add(entry.id to depth+1)
                else if (entry.bytes == null || entry.bytes < 0 || Long.MAX_VALUE - bytes < entry.bytes) complete = false
                else bytes += entry.bytes
            }
            next = page.next?.takeIf { it.isNotBlank() }
            if (next != null && !pageTokens.add(next)) { complete = false; break }
        } while (next != null)
    }
    return DriveFolderSize(bytes,complete)
}

internal actual fun driveTimeZones(): List<String> = ZoneId.getAvailableZoneIds().sorted()
internal actual fun formatDriveTimeInZone(timestamp: String, zone: String?): String = runCatching {
    DateTimeFormatter.ofPattern("dd/MM/yyyy · HH:mm").withZone(if (zone == null) ZoneId.systemDefault() else ZoneId.of(zone))
        .format(Instant.parse(timestamp))
}.getOrDefault(timestamp)
