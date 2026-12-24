package com.cremacloud.core

import androidx.compose.runtime.Composable

internal const val DRIVE_SCOPE = "https://www.googleapis.com/auth/drive.file"
internal const val MAX_DRIVE_SLOT_NOTE = 500
internal const val MAX_DRIVE_FILE_BYTES = 32 * 1024 * 1024

internal const val DRIVE_PRIVATE_METADATA = ".creamcloud-meta-v1.txt"
internal const val DRIVE_PRIVATE_METADATA_KIND = "cc_meta_v1"
internal const val DRIVE_FOLDER_MIME = "application/vnd.google-apps.folder"

/** Bounded, content-addressed thumbnail of one account's actual Mii.
 * The payload is only in the hidden TXT, never in Drive appProperties. */
internal data class DriveMiiAvatar(val profileId: String, val rgbaBase64: String, val sha256: String, val high: DriveMiiHigh? = null)
internal data class DriveMiiHigh(val side: Int, val packedBase64: String, val packedBytes: Int, val sha256: String)
internal expect fun driveMiiPng(avatar: DriveMiiAvatar): ByteArray?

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
    val note: String? = null,
    val sizeBytes: Long? = null,
    val modifiedAt: String? = null,
    val updatedAt: String? = null,
    val updatedFrom: String? = null,
    val driveCreatedAt: String? = null,
    val titleId: String? = null,
    val miiAvatar: DriveMiiAvatar? = null
) {
    val isFolder: Boolean get() = mimeType == DRIVE_FOLDER_MIME
    val isSaveFolder: Boolean get() = isFolder && kind == "save"
    val isBinary: Boolean get() = !mimeType.startsWith("application/vnd.google-apps.")
}
internal data class DriveAccount(val email: String, val folderId: String, val displayName: String? = null, val photoUrl: String? = null)
internal data class DriveFolderSize(val bytes: Long, val complete: Boolean)
internal fun formatDriveBytes(bytes: Long): String {
    val units = listOf("B", "KB", "MB", "GB", "TB")
    var divisor = 1L
    var unit = 0
    while (unit < units.lastIndex && bytes / divisor >= 1000) { divisor *= 1000; unit++ }
    val value = bytes.coerceAtLeast(0)
    val decimal = (value % divisor) * 10 / divisor
    return "${value / divisor}" + (if(decimal > 0 && unit > 0) ".$decimal" else "") + " " + units[unit]
}
internal expect fun driveTimeZones(): List<String>
internal expect fun formatDriveTimeInZone(timestamp: String, zone: String?): String

internal interface DriveAuthorization {
    fun savedAccount(): DriveAccount?
    suspend fun signIn(): String?
    suspend fun accessToken(account: DriveAccount): String
    fun rememberAccount(account: DriveAccount)
    fun rememberProfile(account: DriveAccount) {}
    suspend fun signOut()
}

@Composable
internal expect fun rememberDriveAuthorization(): DriveAuthorization

internal expect object GoogleDrive {
    suspend fun prepareAccount(token: String): DriveAccount
    suspend fun refreshProfile(token:String,account:DriveAccount):DriveAccount
    suspend fun list(token: String, folderId: String): List<DriveFile>
    suspend fun folderSize(token: String, folderId: String): DriveFolderSize
    suspend fun profilePhoto(account: DriveAccount): ByteArray?
    suspend fun readMetadata(token: String, file: DriveFile): DriveFile
    suspend fun upload(
        token: String, folderId: String, name: String, mimeType: String, bytes: ByteArray,
        deviceName: String, uploadedAt: String, onProgress: (Float) -> Unit
    )
    fun formatUploadTime(timestamp: String): String
    suspend fun placeSaveFolder(token: String, parent: String, name: String, titleId: String,
                                device: String, timestamp: String, bytes: ByteArray, note: String? = null,
                                previous: DriveFile? = null): String
    suspend fun placeAccountFolder(token:String,parent:String,name:String,device:String,timestamp:String,
                                   bytes:ByteArray,onProgress:(Float)->Unit = {}):String
    suspend fun fetchSaveFolder(token: String, folderId: String): ByteArray
    suspend fun createFolder(token: String, parentId: String, name: String, deviceName: String)
    suspend fun rename(token: String, id: String, name: String)
    suspend fun replace(token: String, file: DriveFile, mimeType: String, bytes: ByteArray, updatedAt: String, deviceName: String)
    suspend fun trash(token: String, id: String)
    suspend fun saveFile(name: String, mimeType: String, bytes: ByteArray): String
    suspend fun download(token: String, id: String, onProgress: (TransferSample) -> Unit = {}): ByteArray
}
