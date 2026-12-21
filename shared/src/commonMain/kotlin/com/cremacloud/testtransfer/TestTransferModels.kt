package com.cremacloud.testtransfer

import androidx.compose.ui.graphics.ImageBitmap
import com.cremacloud.core.LocalServerEngine
import kotlinx.coroutines.flow.StateFlow

// MÓDULO ACTIVO DE PRUEBA: paquete temporal de intercambio genérico de archivos/imágenes
// (se reemplazará con la sincronización real de guardados).

class PickedTestFile(
    val filename: String,
    val mimeType: String,
    val bytes: ByteArray,
    /** Origen del archivo (URI/path) para no duplicar ni modificar el original. */
    val sourceUri: String? = null
)

enum class TransferDirection(val labelEs: String) {
    RECEIVED_FROM_CLIENT("Recibido del cliente"),
    SENT_TO_SERVER("Enviado al servidor"),
    STAGED_ON_SERVER("Compartido por servidor"),
    DOWNLOADED_FROM_SERVER("Descargado del servidor")
}

enum class PeerTransport(val labelEs: String, val shortLabel: String) {
    USB("Cable USB", "USB"),
    LAN("Red local LAN", "LAN"),
    DRIVE("Google Drive", "Drive")
}

data class TransferredFileRecord(
    val id: String,
    val filename: String,
    val mimeType: String,
    val sizeBytes: Int,
    val sha256: String,
    val sha256Valid: Boolean,
    val direction: TransferDirection,
    val peerName: String,
    val savedPath: String?,
    val previewBytes: ByteArray?,
    val timestamp: String,
    val peerDeviceType: String? = null,
    val peerDeviceName: String? = null,
    val transport: PeerTransport? = null,
    val storageCategory: String? = null
) {
    val isImage: Boolean
        get() = mimeType.startsWith("image/", ignoreCase = true) ||
            filename.substringAfterLast('.', "").lowercase() in setOf("png", "jpg", "jpeg", "webp", "gif", "bmp")
}

data class OutboxFileSummary(
    val id: String,
    val filename: String,
    val mimeType: String,
    val sizeBytes: Int,
    val sha256: String,
    val createdAt: String
)

data class MutualVerificationStatus(
    val mutualVerified: Boolean,
    val serverName: String?,
    val serverDeviceType: String?,
    val dockProbe: com.cremacloud.core.DockProbeStatus? = null,
    val closedByServer: Boolean = false
)

interface TestTransferServerBridge {
    val receivedFiles: StateFlow<List<TransferredFileRecord>>
    val outboxFiles: StateFlow<List<OutboxFileSummary>>
    fun stageFileForClients(file: PickedTestFile): OutboxFileSummary
    fun clearAll()
}

interface TestTransferClientBridge {
    suspend fun uploadFile(
        baseUrl: String,
        senderName: String,
        senderDeviceType: String,
        file: PickedTestFile,
        onProgress: (com.cremacloud.core.TransferSample) -> Unit = {}
    ): TransferredFileRecord

    suspend fun listOutbox(baseUrl: String): List<OutboxFileSummary>

    suspend fun downloadOutboxFile(
        baseUrl: String,
        item: OutboxFileSummary,
        targetDir: String,
        onProgress: (com.cremacloud.core.TransferSample) -> Unit = {}
    ): TransferredFileRecord

    suspend fun checkMutualVerification(baseUrl: String): MutualVerificationStatus

    suspend fun reportVerification(
        baseUrl: String,
        senderName: String,
        senderDeviceType: String
    ): Boolean

    suspend fun publishDockProbe(baseUrl: String, senderName: String, senderType: String,
        status: com.cremacloud.core.DockProbeStatus): Boolean = false

    suspend fun clearRemoteHistory(baseUrl: String): Boolean

    /** Avisa al servidor remoto que este dispositivo cierra la conexión. */
    suspend fun notifyDisconnect(baseUrl: String): Boolean
}

expect suspend fun pickLocalTestFile(): PickedTestFile?
expect fun decodeImagePreviewOrNull(bytes: ByteArray, filename: String, mimeType: String): ImageBitmap?
expect fun canOpenSavedFile(): Boolean
expect fun openSavedFile(path: String): Boolean
expect fun getClientDownloadsDirectory(): String
// Publica un archivo descargado en un lugar visible para el usuario (p. ej. la
// carpeta Descargas del sistema en Android). Devuelve una ruta o URI visible, o
// null si no fue posible (en ese caso se conserva la ruta interna original).
expect fun publishDownloadedFile(filePath: String, filename: String, mimeType: String, category: String? = null): String?

// Publica un archivo recibido por el servidor (host) en un lugar visible para el
// usuario (p. ej. Descargas/CremaCloud en Android). Devuelve una URI/ruta visible
// o null si no fue posible (se conserva la ruta interna original).
expect fun publishReceivedFile(filePath: String, filename: String, mimeType: String, category: String? = null): String?

// Guarda un archivo descargado dentro de la carpeta de destino definida por el
// usuario (SAF). Devuelve una URI/path visible o null si no hay carpeta definida.
expect fun saveDownloadedFileToConfiguredFolder(bytes: ByteArray, filename: String, mimeType: String, category: String? = null): String?

// Guarda un archivo recibido por el servidor (host) dentro de la carpeta de destino
// definida por el usuario (SAF en Android / ruta persistida en escritorio). Devuelve
// una URI/path visible o null si no hay carpeta definida.
expect fun saveReceivedFileToConfiguredFolder(bytes: ByteArray, filename: String, mimeType: String, category: String? = null): String?

// Escanea una carpeta local (o MediaStore en Android) en busca de archivos ya
// descargados, para restaurar el historial tras reinstalar la app.
expect fun scanExistingTransferFiles(directoryOrHint: String): List<TransferredFileRecord>
expect fun createTestTransferClient(): TestTransferClientBridge
expect fun LocalServerEngine.testTransferServerBridge(): TestTransferServerBridge?
