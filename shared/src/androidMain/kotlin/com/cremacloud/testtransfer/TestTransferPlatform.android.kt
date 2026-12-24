package com.cremacloud.testtransfer

import com.cremacloud.core.tr
import android.graphics.BitmapFactory
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.cremacloud.core.CremaAndroidContext
import com.cremacloud.core.LocalServerEngine
import com.cremacloud.core.currentIsoTimestamp
import com.cremacloud.network.EmbeddedLocalServer
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume

// MÓDULO ACTIVO DE PRUEBA: implementación temporal del intercambio de archivos/imágenes.

object CremaAndroidFileBridge {
    @Volatile
    private var launchPicker: (((PickedTestFile?) -> Unit) -> Unit)? = null

    fun registerPicker(launcher: ((PickedTestFile?) -> Unit) -> Unit) {
        launchPicker = launcher
    }

    internal suspend fun pick(): PickedTestFile? {
        val launcher = launchPicker ?: return null
        return suspendCancellableCoroutine { cont ->
            launcher { result ->
                if (cont.isActive) {
                    cont.resume(result)
                }
            }
        }
    }
}

actual suspend fun pickLocalTestFile(): PickedTestFile? = CremaAndroidFileBridge.pick()

actual fun decodeImagePreviewOrNull(bytes: ByteArray, filename: String, mimeType: String): ImageBitmap? {
    if (!TestTransferServerStore.isImageFile(filename, mimeType)) return null
    return runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, bounds)
        var sample = 1
        while (bounds.outWidth / sample > 384 || bounds.outHeight / sample > 384) {
            sample *= 2
        }
        val opts = BitmapFactory.Options().apply { inSampleSize = sample }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, opts)?.asImageBitmap()
    }.getOrNull()
}

actual fun canOpenSavedFile(): Boolean = true

actual fun openSavedFile(path: String): Boolean = runCatching {
    val context = CremaAndroidContext.appContext() ?: return@runCatching false

    val baseIntent: android.content.Intent = if (path.startsWith("content://")) {
        android.content.Intent(android.content.Intent.ACTION_VIEW).apply {
            val uri=android.net.Uri.parse(path)
            setDataAndType(uri,context.contentResolver.getType(uri) ?: "application/octet-stream")
            addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
    } else {
        val file = java.io.File(path)
        if (!file.isFile) return@runCatching false
        val uri = androidx.core.content.FileProvider.getUriForFile(
            context,
            "${context.packageName}.fileprovider",
            file
        )
        android.content.Intent(android.content.Intent.ACTION_VIEW).apply {
            setDataAndType(uri, TestTransferServerStore.guessMimeType(file.name))
            addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
    }

    // Siempre muestra el selector "Abrir con…" para que el usuario elija la app
    // según el formato (video, documento, imagen, etc.).
    val chooser = android.content.Intent.createChooser(baseIntent, tr("android_open_with"))
    chooser.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
    context.startActivity(chooser)
    true
}.getOrDefault(false)

actual fun publishDownloadedFile(filePath: String, filename: String, mimeType: String, category: String?): String? {
    val ctx = CremaAndroidContext.appContext() ?: return null
    return runCatching {
        val src = java.io.File(filePath)
        if (!src.isFile) return@runCatching null

        if (android.os.Build.VERSION.SDK_INT >= 29) {
            val resolver = ctx.contentResolver
            val values = android.content.ContentValues().apply {
                put(android.provider.MediaStore.Downloads.IS_PENDING, 1)
                put(android.provider.MediaStore.Downloads.DISPLAY_NAME, filename)
                put(android.provider.MediaStore.Downloads.MIME_TYPE, mimeType)
                put(
                    android.provider.MediaStore.Downloads.RELATIVE_PATH,
                    android.os.Environment.DIRECTORY_DOWNLOADS + "/CremaCloud" + (category?.let { "/$it" } ?: "")
                )
            }
            val uri = resolver.insert(
                android.provider.MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                values
            ) ?: return@runCatching null
            try {
                val out = resolver.openOutputStream(uri) ?: error(tr("android_download_file_open_failed"))
                out.use { os -> src.inputStream().use { it.copyTo(os) } }
                val ready = android.content.ContentValues().apply { put(android.provider.MediaStore.Downloads.IS_PENDING, 0) }
                check(resolver.update(uri, ready, null, null) == 1) { tr("android_download_publish_failed") }
                uri.toString()
            } catch (failure: Exception) {
                runCatching { resolver.delete(uri, null, null) }
                throw failure
            }
        } else {
            val granted = androidx.core.content.ContextCompat.checkSelfPermission(
                ctx,
                android.Manifest.permission.WRITE_EXTERNAL_STORAGE
            ) == android.content.pm.PackageManager.PERMISSION_GRANTED
            if (!granted) return@runCatching null
            val dir = java.io.File(
                android.os.Environment.getExternalStoragePublicDirectory(
                    android.os.Environment.DIRECTORY_DOWNLOADS
                ),
                "CremaCloud" + (category?.let { "/$it" } ?: "")
            ).apply { mkdirs() }
            val original = java.io.File(dir, filename)
            val dest = if (category != null && original.exists()) java.io.File(dir, "${java.util.UUID.randomUUID()}_$filename") else original
            src.copyTo(dest, overwrite = category == null)
            dest.absolutePath
        }
    }.getOrNull()
}

actual fun publishReceivedFile(filePath: String, filename: String, mimeType: String, category: String?): String? {
    // Publica lo recibido por el servidor (host) en Descargas/CremaCloud para que
    // el usuario pueda encontrarlo con el explorador del dispositivo.
    return publishDownloadedFile(filePath, filename, mimeType, category)
}

actual fun saveReceivedFileToConfiguredFolder(bytes: ByteArray, filename: String, mimeType: String, category: String?): String? {
    // Reutiliza el mismo mecanismo de guardado en la carpeta elegida (SAF).
    return saveDownloadedFileToConfiguredFolder(bytes, filename, mimeType, category)
}

actual fun saveDownloadedFileToConfiguredFolder(bytes: ByteArray, filename: String, mimeType: String, category: String?): String? {
    val ctx = CremaAndroidContext.appContext() ?: return null
    val configuredUri = com.cremacloud.core.getConfiguredStorageFolderUri() ?: return null
    return runCatching {
        val treeUri = android.net.Uri.parse(configuredUri)
        val docId = com.cremacloud.core.configuredWorkspaceDocumentId() ?: android.provider.DocumentsContract.getTreeDocumentId(treeUri)
        val root = android.provider.DocumentsContract.buildDocumentUriUsingTree(treeUri, docId)
        var parentDoc = root
        category?.split('/')?.forEach { part ->
            if (part.isBlank() || part == "." || part == ".." || '\\' in part) return@runCatching null
            parentDoc = transferSubfolder(ctx, treeUri, parentDoc, part) ?: return@runCatching null
        }
        val createdUri = android.provider.DocumentsContract.createDocument(
            ctx.contentResolver,
            parentDoc,
            mimeType.ifBlank { "application/octet-stream" },
            filename
        ) ?: return@runCatching null
        try {
            val output = ctx.contentResolver.openOutputStream(createdUri) ?: error(tr("android_selected_folder_open_failed"))
            output.use { out -> out.write(bytes) }
            createdUri.toString()
        } catch (failure: Exception) {
            runCatching { android.provider.DocumentsContract.deleteDocument(ctx.contentResolver, createdUri) }
            throw failure
        }
    }.getOrNull()
}

private fun transferSubfolder(
    ctx: android.content.Context, tree: android.net.Uri, parent: android.net.Uri, name: String
): android.net.Uri? = synchronized(transferFolderLock) {
    val resolver = ctx.contentResolver
    
    val children = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(
        tree, android.provider.DocumentsContract.getDocumentId(parent)
    )
    val existing = resolver.query(children, arrayOf(
        android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID, android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME, android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE
    ), null, null, null)?.use { rows ->
        while (rows.moveToNext()) {
            if (rows.getString(1) == name && rows.getString(2) == android.provider.DocumentsContract.Document.MIME_TYPE_DIR)
                return@use android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, rows.getString(0))
        }
        null
    }
    existing ?: android.provider.DocumentsContract.createDocument(resolver, parent, android.provider.DocumentsContract.Document.MIME_TYPE_DIR, name)
}

private val transferFolderLock = Any()

actual fun getClientDownloadsDirectory(): String {
    val context = CremaAndroidContext.appContext()
    val legacyGranted = android.os.Build.VERSION.SDK_INT < 29 && context != null &&
        androidx.core.content.ContextCompat.checkSelfPermission(
            context, android.Manifest.permission.WRITE_EXTERNAL_STORAGE
        ) == android.content.pm.PackageManager.PERMISSION_GRANTED
    return if (legacyGranted) {
        // Android 8-9: carpeta pública y visible (no conflictiva).
        java.io.File(
            android.os.Environment.getExternalStoragePublicDirectory(
                android.os.Environment.DIRECTORY_DOWNLOADS
            ),
            "CremaCloud"
        ).absolutePath
    } else {
        // Android 10+: la carpeta interna se usa como destino temporal y luego el
        // archivo se publica vía MediaStore en Descargas/CremaCloud.
        CremaAndroidContext.downloadsRootPath()
    }
}

actual fun scanExistingTransferFiles(directoryOrHint: String): List<TransferredFileRecord> {
    val ctx = CremaAndroidContext.appContext() ?: return emptyList()
    val result = mutableListOf<TransferredFileRecord>()

    if (android.os.Build.VERSION.SDK_INT >= 29) {
        val projection = arrayOf(
            android.provider.MediaStore.Downloads._ID,
            android.provider.MediaStore.Downloads.DISPLAY_NAME,
            android.provider.MediaStore.Downloads.MIME_TYPE,
            android.provider.MediaStore.Downloads.SIZE,
            android.provider.MediaStore.Downloads.DATE_ADDED,
            android.provider.MediaStore.Downloads.RELATIVE_PATH
        )
        val selection = "${android.provider.MediaStore.Downloads.RELATIVE_PATH} LIKE ?"
        val args = arrayOf("Download/CremaCloud/%")
        runCatching {
            ctx.contentResolver.query(
                android.provider.MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                projection,
                selection,
                args,
                "${android.provider.MediaStore.Downloads.DATE_ADDED} DESC"
            )?.use { cursor ->
                val idCol = cursor.getColumnIndex(android.provider.MediaStore.Downloads._ID)
                val nameCol = cursor.getColumnIndex(android.provider.MediaStore.Downloads.DISPLAY_NAME)
                val mimeCol = cursor.getColumnIndex(android.provider.MediaStore.Downloads.MIME_TYPE)
                val dateCol = cursor.getColumnIndexOrThrow(android.provider.MediaStore.Downloads.DATE_ADDED)
                val sizeCol = cursor.getColumnIndex(android.provider.MediaStore.Downloads.SIZE)
                val pathCol = cursor.getColumnIndex(android.provider.MediaStore.Downloads.RELATIVE_PATH)
                while (cursor.moveToNext()) {
                    val id = cursor.getLong(idCol)
                    val name = cursor.getString(nameCol) ?: continue
                    val mime = cursor.getString(mimeCol) ?: "application/octet-stream"
                    val size = cursor.getLong(sizeCol).coerceIn(0,Int.MAX_VALUE.toLong()).toInt()
                    val uri = android.content.ContentUris.withAppendedId(
                        android.provider.MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                        id
                    )
                    result.add(
                        TransferredFileRecord(
                            id = "scan-content-$id",
                            filename = name,
                            mimeType = mime,
                            sizeBytes = size,
                            sha256 = "",
                            sha256Valid = false,
                            direction = TransferDirection.DOWNLOADED_FROM_SERVER,
                            peerName = "local",
                            savedPath = uri.toString(),
                            storageCategory = cursor.getString(pathCol)?.trimEnd('/')?.substringAfterLast('/')
                                ?.takeIf { it == MULTIMEDIA_FOLDER || it == SAVES_FOLDER },
                            previewBytes = null,
                            timestamp = java.time.Instant.ofEpochSecond(cursor.getLong(dateCol)).toString()
                        )
                    )
                }
            }
        }
    } else {
        // Android 8-9: escaneo directo de la carpeta pública Descargas/CremaCloud.
        runCatching {
            val dir = java.io.File(directoryOrHint)
            if (!dir.isDirectory) return@runCatching
            transferDirectories(dir).flatMap { it.listFiles().orEmpty().asList() }.filter { it.isFile }.forEach { f ->
                val safe = f.name
                result.add(
                    TransferredFileRecord(
                        id = "scan-file-${f.absolutePath.hashCode()}",
                        filename = safe,
                        mimeType = TestTransferServerStore.guessMimeType(safe),
                        sizeBytes = f.length().coerceIn(0,Int.MAX_VALUE.toLong()).toInt(),
                        sha256 = "",
                        sha256Valid = false,
                        direction = TransferDirection.DOWNLOADED_FROM_SERVER,
                        peerName = "local",
                        savedPath = f.absolutePath,
                        storageCategory = if (f.parentFile?.parentFile?.name=="Debug") "Debug/${f.parentFile.name}" else f.parentFile?.name?.takeIf { it == MULTIMEDIA_FOLDER || it == SAVES_FOLDER },
                        previewBytes = null,
                        timestamp = java.time.Instant.ofEpochMilli(f.lastModified()).toString()
                    )
                )
            }
        }
    }

    // También escanea la carpeta interna donde el servidor guarda lo recibido del
    // cliente (por si no se pudo publicar a Descargas/CremaCloud).
    runCatching {
        val recvDir = java.io.File(CremaAndroidContext.storageRootPath(), "test_transfers/received")
        if (recvDir.isDirectory) {
            transferDirectories(recvDir).flatMap { it.listFiles().orEmpty().asList() }.filter { it.isFile }.forEach { f ->
                val safe = f.name
                result.add(
                    TransferredFileRecord(
                        id = "scan-recv-${f.absolutePath.hashCode()}",
                        filename = safe,
                        mimeType = TestTransferServerStore.guessMimeType(safe),
                        sizeBytes = f.length().coerceIn(0,Int.MAX_VALUE.toLong()).toInt(),
                        sha256 = "",
                        sha256Valid = false,
                        direction = TransferDirection.RECEIVED_FROM_CLIENT,
                        peerName = "local",
                        savedPath = f.absolutePath,
                        storageCategory = f.parentFile?.name?.takeIf { it == MULTIMEDIA_FOLDER || it == SAVES_FOLDER },
                        previewBytes = null,
                        timestamp = java.time.Instant.ofEpochMilli(f.lastModified()).toString()
                    )
                )
            }
        }
    }

    // También escanea la carpeta personalizada definida por el usuario (SAF).
    result += scanConfiguredStorageFolder()

    // Evita duplicados entre fuentes (mismo nombre + tamaño).
    val seen = hashSetOf<String>()
    return result.filter { seen.add(it.filename + "|" + it.sizeBytes) }
}

private fun scanConfiguredStorageFolder(): List<TransferredFileRecord> {
    val ctx = CremaAndroidContext.appContext() ?: return emptyList()
    val configuredUri = com.cremacloud.core.getConfiguredStorageFolderUri() ?: return emptyList()
    val out = mutableListOf<TransferredFileRecord>()
    runCatching {
        val treeUri = android.net.Uri.parse(configuredUri)
        val docId = com.cremacloud.core.configuredWorkspaceDocumentId() ?: android.provider.DocumentsContract.getTreeDocumentId(treeUri)
        val projection = arrayOf(
            android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE,
            android.provider.DocumentsContract.Document.COLUMN_SIZE
        )
        fun scan(parentId: String, category: String? = null) {
            val childrenUri = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentId)
            ctx.contentResolver.query(childrenUri, projection, null, null, null)?.use { cursor ->
                val idCol = cursor.getColumnIndex(android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID)
                val nameCol = cursor.getColumnIndex(android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME)
                val mimeCol = cursor.getColumnIndex(android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE)
                val sizeCol = cursor.getColumnIndex(android.provider.DocumentsContract.Document.COLUMN_SIZE)
                while (cursor.moveToNext()) {
                    val docIdChild = cursor.getString(idCol) ?: continue
                    val mime = cursor.getString(mimeCol) ?: "application/octet-stream"
                    val name = cursor.getString(nameCol) ?: docIdChild.substringAfterLast("/")
                    if (mime == android.provider.DocumentsContract.Document.MIME_TYPE_DIR) {
                        if (category == null && (name == SAVES_FOLDER || name == MULTIMEDIA_FOLDER || name == "Debug")) scan(docIdChild, name)
                        else if (category=="Debug" && name.matches(Regex("""\d{4}-\d{2}-\d{2}"""))) scan(docIdChild,"Debug/$name")
                        continue
                    }
                    val size = cursor.getLong(sizeCol).coerceIn(0,Int.MAX_VALUE.toLong()).toInt()
                    val docUri = android.provider.DocumentsContract.buildDocumentUriUsingTree(treeUri, docIdChild)
                    out.add(
                        TransferredFileRecord(
                            id = "scan-configured-$docIdChild",
                            filename = name,
                            mimeType = mime,
                            sizeBytes = size,
                            sha256 = "",
                            sha256Valid = false,
                            direction = TransferDirection.DOWNLOADED_FROM_SERVER,
                            peerName = "local",
                            savedPath = docUri.toString(),
                            storageCategory = category,
                            previewBytes = null,
                            timestamp = currentIsoTimestamp()
                        )
                    )
                }
            }
        }
        scan(docId)
    }
    return out
}

actual fun createTestTransferClient(): TestTransferClientBridge = HttpTestTransferClient()

actual fun LocalServerEngine.testTransferServerBridge(): TestTransferServerBridge? {
    return (this as? EmbeddedLocalServer)?.testTransferStore
}

internal fun prepareAndroidWorkspace(ctx: android.content.Context, tree: android.net.Uri, selectedWorkspace: Boolean): String {
    val contractId = android.provider.DocumentsContract.getTreeDocumentId(tree)
    val selected = android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, contractId)
    val root = if (selectedWorkspace) selected else checkNotNull(transferSubfolder(ctx, tree, selected, "CreamCloud")) {
        tr("android_workspace_create_failed")
    }
    listOf("Saves", "Cuentas", "Multimedia", "Debug").forEach { name ->
        checkNotNull(transferSubfolder(ctx, tree, root, name)) { tr("android_workspace_subfolder_create_failed", name) }
    }
    return android.provider.DocumentsContract.getDocumentId(root)
}
