package com.cremacloud.core

import androidx.compose.runtime.Composable

internal const val DRIVE_SCOPE = "https://www.googleapis.com/auth/drive.file"
internal const val MAX_DRIVE_SLOT_NOTE = 500
internal const val MAX_DRIVE_FILE_BYTES = 32 * 1024 * 1024

internal const val DRIVE_FOLDER_MIME = "application/vnd.google-apps.folder"

internal data class DriveFile(
    val id: String,
    val name: String,
    val mimeType: String,
    val canDownload: Boolean,
    val canRename: Boolean,
    val canModifyContent: Boolean,
    val canTrash: Boolean,
    val uploadedFrom: String? = null,
    val uploadedAt: String? = null,
    val kind: String? = null,
    val note: String? = null
) {
    val isFolder: Boolean get() = mimeType == DRIVE_FOLDER_MIME
    val isSaveFolder: Boolean get() = isFolder && kind == "save"
    val isBinary: Boolean get() = !mimeType.startsWith("application/vnd.google-apps.")
}
internal data class DriveAccount(val email: String, val folderId: String)

internal interface DriveAuthorization {
    fun savedAccount(): DriveAccount?
    suspend fun signIn(): String?
    suspend fun accessToken(account: DriveAccount): String
    fun rememberAccount(account: DriveAccount)
    suspend fun signOut()
}

@Composable
internal expect fun rememberDriveAuthorization(): DriveAuthorization

internal expect object GoogleDrive {
    suspend fun prepareAccount(token: String): DriveAccount
    suspend fun list(token: String, folderId: String): List<DriveFile>
    suspend fun upload(
        token: String, folderId: String, name: String, mimeType: String, bytes: ByteArray,
        deviceName: String, uploadedAt: String, onProgress: (Float) -> Unit
    )
    fun formatUploadTime(timestamp: String): String
    suspend fun placeSaveFolder(token: String, parent: String, name: String, titleId: String,
                                device: String, timestamp: String, bytes: ByteArray, note: String? = null): String
    suspend fun fetchSaveFolder(token: String, folderId: String): ByteArray
    suspend fun createFolder(token: String, parentId: String, name: String)
    suspend fun rename(token: String, id: String, name: String)
    suspend fun replace(token: String, id: String, mimeType: String, bytes: ByteArray)
    suspend fun trash(token: String, id: String)
    suspend fun saveFile(name: String, mimeType: String, bytes: ByteArray): String
    suspend fun download(token: String, id: String, onProgress: (TransferSample) -> Unit = {}): ByteArray
}
