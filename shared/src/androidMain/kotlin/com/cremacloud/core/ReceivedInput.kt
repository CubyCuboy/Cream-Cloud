package com.cremacloud.core

import android.net.Uri
import java.io.File
import java.io.InputStream

internal actual fun openReceivedInput(path: String): InputStream? =
    if (path.startsWith("content://")) {
        CremaAndroidContext.appContext()?.contentResolver?.openInputStream(Uri.parse(path))
    } else File(path).takeIf { it.isFile }?.inputStream()


internal actual val canShareReceivedBackup: Boolean = true

internal actual fun shareReceivedBackup(path: String): Boolean {
    val context = CremaAndroidContext.appContext() ?: return false
    return runCatching {
        val uri = if (path.startsWith("content://")) Uri.parse(path) else
            androidx.core.content.FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", File(path))
        val send = android.content.Intent(android.content.Intent.ACTION_SEND).apply {
            type = "application/zip"
            putExtra(android.content.Intent.EXTRA_STREAM, uri)
            clipData = android.content.ClipData.newUri(context.contentResolver, "Respaldo CreamCloud", uri)
            addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(android.content.Intent.createChooser(send,"Compartir respaldo").apply {
            addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
        })
        true
    }.getOrDefault(false)
}

internal actual fun publishBackupFolder(folder: java.io.File): String? {
    val configured = getConfiguredStorageFolderUri() ?: return null
    val resolver = CremaAndroidContext.appContext()?.contentResolver ?: return null
    val tree = android.net.Uri.parse(configured)
    val root = android.provider.DocumentsContract.buildDocumentUriUsingTree(
        tree, android.provider.DocumentsContract.getTreeDocumentId(tree)
    )
    val folderMime = android.provider.DocumentsContract.Document.MIME_TYPE_DIR
    val stage = android.provider.DocumentsContract.createDocument(resolver, root, folderMime, ".creamcloud-" + folder.name)
        ?: error("No se pudo crear la carpeta en el destino elegido.")
    fun copy(source: java.io.File, parent: android.net.Uri) {
        for (file in source.listFiles().orEmpty()) {
            val target = android.provider.DocumentsContract.createDocument(
                resolver, parent, if (file.isDirectory) folderMime else "application/octet-stream", file.name
            ) ?: error("No se pudo guardar " + file.name)
            if (file.isDirectory) copy(file, target)
            else file.inputStream().use { input ->
                val stream = resolver.openOutputStream(target) ?: error("No se pudo abrir " + file.name)
                stream.use { output -> input.copyTo(output) }
            }
        }
    }
    try {
        copy(folder, stage)
        val complete = android.provider.DocumentsContract.renameDocument(resolver, stage, folder.name)
            ?: error("El proveedor no pudo publicar la carpeta completa.")
        return complete.toString()
    } catch (e: Exception) {
        runCatching { android.provider.DocumentsContract.deleteDocument(resolver, stage) }
        throw e
    }
}
