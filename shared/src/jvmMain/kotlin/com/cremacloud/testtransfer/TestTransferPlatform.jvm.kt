package com.cremacloud.testtransfer

import com.cremacloud.core.tr
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.toComposeImageBitmap
import com.cremacloud.core.LocalServerEngine
import com.cremacloud.core.currentIsoTimestamp
import com.cremacloud.network.EmbeddedLocalServer
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import org.jetbrains.skia.Image
import java.awt.Desktop
import java.awt.FileDialog
import java.awt.Frame
import java.io.File
import javax.swing.SwingUtilities
import kotlin.coroutines.resume

// MÓDULO ACTIVO DE PRUEBA: implementación temporal del intercambio de archivos/imágenes.

actual suspend fun pickLocalTestFile(): PickedTestFile? = withContext(Dispatchers.IO) {
    val selectedFile = suspendCancellableCoroutine<File?> { cont ->
        SwingUtilities.invokeLater {
            try {
                val dialog = FileDialog(null as Frame?, tr("desktop_test_file_choose"), FileDialog.LOAD)
                dialog.isVisible = true
                val dir = dialog.directory
                val file = dialog.file
                if (dir != null && file != null) {
                    cont.resume(File(dir, file))
                } else {
                    cont.resume(null)
                }
            } catch (_: Throwable) {
                cont.resume(null)
            }
        }
    } ?: return@withContext null

    if (!selectedFile.isFile || selectedFile.length() > 50L * 1024L * 1024L) {
        return@withContext null
    }
    val bytes = selectedFile.readBytes()
    PickedTestFile(
        filename = selectedFile.name,
        mimeType = TestTransferServerStore.guessMimeType(selectedFile.name),
        bytes = bytes
    )
}

actual fun decodeImagePreviewOrNull(bytes: ByteArray, filename: String, mimeType: String): ImageBitmap? {
    if (!TestTransferServerStore.isImageFile(filename, mimeType)) return null
    return runCatching {
        Image.makeFromEncoded(bytes).toComposeImageBitmap()
    }.getOrNull()
}

actual fun canOpenSavedFile(): Boolean = Desktop.isDesktopSupported()

actual fun openSavedFile(path: String): Boolean {
    return runCatching {
        val f = File(path)
        if (!f.exists() || !Desktop.isDesktopSupported()) return false
        Desktop.getDesktop().open(f)
        true
    }.getOrDefault(false)
}

actual fun getClientDownloadsDirectory(): String {
    return File(System.getProperty("user.home"), "CremaCloudServer/test_transfers/downloaded").absolutePath
}

actual fun publishDownloadedFile(filePath: String, filename: String, mimeType: String, category: String?): String? = null

actual fun publishReceivedFile(filePath: String, filename: String, mimeType: String, category: String?): String? = filePath

actual fun saveReceivedFileToConfiguredFolder(bytes: ByteArray, filename: String, mimeType: String, category: String?): String? {
    return saveDownloadedFileToConfiguredFolder(bytes, filename, mimeType, category)
}

actual fun saveDownloadedFileToConfiguredFolder(bytes: ByteArray, filename: String, mimeType: String, category: String?): String? {
    // Escritorio: respeta la carpeta elegida por el usuario (persistida).
    val destDir = com.cremacloud.core.configuredStorageFolderPathJvm() ?: return null
    return runCatching {
        val dir = File(destDir).let { parent -> category?.let(parent::resolve) ?: parent }.apply { mkdirs() }
        val safe = TestTransferServerStore.sanitizeFilename(filename)
        val original = File(dir, safe)
        val dest = if (category != null && original.exists()) File(dir, "${java.util.UUID.randomUUID()}_$safe") else original
        dest.writeBytes(bytes)
        dest.absolutePath
    }.getOrNull()
}

actual fun scanExistingTransferFiles(directoryOrHint: String): List<TransferredFileRecord> {
    val result = mutableListOf<TransferredFileRecord>()
    fun scanDir(dir: File) {
        if (!dir.isDirectory) return
        dir.listFiles()?.filter { it.isFile }?.forEach { f ->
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
                    peerName = if (dir.name == "Drive") "Google Drive" else "local",
                    transport = PeerTransport.DRIVE.takeIf { dir.name == "Drive" },
                    savedPath = f.absolutePath,
                    storageCategory = if (f.parentFile?.parentFile?.name=="Debug") "Debug/${f.parentFile.name}" else f.parentFile?.name?.takeIf { it == MULTIMEDIA_FOLDER || it == SAVES_FOLDER },
                    previewBytes = null,
                    timestamp = java.time.Instant.ofEpochMilli(f.lastModified()).toString()
                )
            )
        }
    }
    runCatching {
        val root = File(directoryOrHint)
        (transferDirectories(root) + root.resolve("Drive")).forEach(::scanDir)
    }
    // También escanea la carpeta de destino elegida por el usuario.
    com.cremacloud.core.configuredStorageFolderPathJvm()?.let { path ->
        runCatching { transferDirectories(File(path)).forEach(::scanDir) }
    }
    return result
}

actual fun createTestTransferClient(): TestTransferClientBridge = HttpTestTransferClient()

actual fun LocalServerEngine.testTransferServerBridge(): TestTransferServerBridge? {
    return (this as? EmbeddedLocalServer)?.testTransferStore
}
