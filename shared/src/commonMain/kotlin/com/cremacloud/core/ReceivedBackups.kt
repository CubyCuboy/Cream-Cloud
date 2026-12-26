package com.cremacloud.core

internal const val LAN_SAVE_TREE_MIME = "application/vnd.cremacloud.save-tree"

/** Existing on-disk profile labels are canonical; present known fallback aliases in the UI language. */
internal fun displayProfileName(id: String, name: String): String = when {
    id == "common" -> tr("core_profile_shared_data")
    name == "Perfil $id" -> tr("core_profile_fallback_id", id)
    else -> name
}

internal data class BackupProfile(val id: String, val name: String) {
    val displayName: String get() = displayProfileName(id, name)
}
internal data class BackupGame(val id: String, val name: String, val profiles: List<BackupProfile>)
internal data class ReceivedBackup(
    val id: String, val name: String, val source: String, val transport: String,
    val receivedAt: String, val originalAt: String?, val games: List<BackupGame>, val issue: String?, val note: String? = null
)

internal expect val canShareReceivedBackup: Boolean
internal expect fun shareReceivedBackup(path: String): Boolean

internal expect object ReceivedBackups {
    suspend fun addTree(name: String, bytes: ByteArray, source: String, transport: String, originalAt: String?): ReceivedBackup
    suspend fun setNote(id: String, note: String)
    suspend fun list(): List<ReceivedBackup>
    suspend fun ingestLan(record: com.cremacloud.testtransfer.TransferredFileRecord): Boolean
    suspend fun add(name: String, bytes: ByteArray, source: String, transport: String, originalAt: String?): ReceivedBackup
    suspend fun remove(id: String)
    suspend fun bytes(id: String): ByteArray
    suspend fun tree(id: String, game: BackupGame?, profiles: Set<String>): ByteArray
    suspend fun exportFolder(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>): String
    suspend fun inspect(bytes: ByteArray): List<BackupGame>
    suspend fun select(bytes: ByteArray, game: BackupGame, profiles: Set<String>): ByteArray
    suspend fun merge(base: ByteArray, update: ByteArray, game: BackupGame): ByteArray
}
