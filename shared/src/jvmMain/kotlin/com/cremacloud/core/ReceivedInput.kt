package com.cremacloud.core

import java.io.File
import java.io.InputStream

internal actual fun openReceivedInput(path: String): InputStream? =
    File(path).takeIf { it.isFile }?.inputStream()


internal actual val canShareReceivedBackup: Boolean = false
internal actual fun shareReceivedBackup(path: String): Boolean = false

internal actual fun publishBackupFolder(folder: java.io.File): String? {
    val configured = configuredStorageFolderPathJvm() ?: return null
    val parent = java.io.File(configured, "Saves").apply { mkdirs() }
    val stage = java.nio.file.Files.createTempDirectory(parent.toPath(), ".exporting-").toFile()
    try {
        val pending = java.io.File(stage, folder.name)
        check(folder.copyRecursively(pending)) { "No se pudo copiar la carpeta." }
        val destination = java.io.File(parent, folder.name)
        java.nio.file.Files.move(pending.toPath(), destination.toPath(), java.nio.file.StandardCopyOption.ATOMIC_MOVE)
        return destination.absolutePath
    } finally {
        stage.deleteRecursively()
    }
}
