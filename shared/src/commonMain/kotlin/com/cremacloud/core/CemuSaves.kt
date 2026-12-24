package com.cremacloud.core

import androidx.compose.ui.graphics.ImageBitmap

internal enum class WiiUEmulator(val label: String) { CEMU("Cemu"), FRACTAL("Fractal") }

internal expect fun emulatorOptions(): List<WiiUEmulator>
internal expect fun isEmulatorInstalled(emulator: WiiUEmulator): Boolean
internal expect fun emulatorAppIcon(emulator: WiiUEmulator, install: CemuInstall?): ImageBitmap?

internal data class CemuProfile(val id: String, val name: String, val portrait: ByteArray? = null) {
    val displayName: String get() = displayProfileName(id, name)
}
internal data class CemuTitle(val id: String, val name: String, val saves: List<String> = emptyList(), val productCode: String? = null)
internal data class CemuInstall(
    val location: String,
    val profiles: List<CemuProfile>,
    val titles: List<CemuTitle>,
    val emulator: WiiUEmulator = WiiUEmulator.CEMU,
    val rootId: String = location,
    val activeProfileId: String? = null
)

internal expect fun chooseCemuFolder(onResult: (String?) -> Unit)

internal data class CemuAccountImportPreview(
    val install: CemuInstall,
    val backupId: String,
    val sourceId: String,
    val sourceName: String,
    val portrait: ByteArray?,
    val newProfileId: String,
    val canMakePrimary: Boolean,
    val recoveryPending: Boolean,
    internal val sourceFingerprint: String,
    internal val settingsFingerprint: String?,
    internal val settingsStorageId: String?
)
internal data class CemuAccountImportResult(val profileId:String,val primary:Boolean,val settingsBackup:String?)

internal data class SaveVersionComparison(val added: Int, val changed: Int, val removed: Int, val unchanged: Int)

internal expect object CemuSaves {
    fun selectedEmulator(): WiiUEmulator
    suspend fun selectEmulator(emulator: WiiUEmulator): CemuInstall?
    suspend fun previewAccountImport(install:CemuInstall,backupId:String,sourceId:String):CemuAccountImportPreview
    suspend fun importLocalAccount(preview:CemuAccountImportPreview,makePrimary:Boolean,emulatorClosed:Boolean):CemuAccountImportResult
    suspend fun recoverAccountSelection(install:CemuInstall,emulatorClosed:Boolean):String
    suspend fun importAccountAppearance(install: CemuInstall, backupId: String, sourceId: String, targetId: String)
    suspend fun scan(): CemuInstall?
    suspend fun configure(path: String): CemuInstall
    suspend fun configureFor(emulator: WiiUEmulator, path: String): CemuInstall
    suspend fun inspect(): List<EmulatorInventory>
    suspend fun consoleProfile(game: String, profile: String): String?
    suspend fun extractProfile(install: CemuInstall, profile: String, includeCommon: Boolean): ReceivedBackup
    suspend fun extractGame(install: CemuInstall, game: CemuTitle, profile: String, includeCommon: Boolean): ReceivedBackup
    /** Scope contains only explicitly chosen, currently registered IDs (or shared-only). */
    suspend fun extractGameProfiles(install:CemuInstall,game:CemuTitle,profiles:Set<String>,includeCommon:Boolean):ReceivedBackup
    suspend fun extractProfiles(install:CemuInstall,profiles:Set<String>,includeCommon:Boolean):ReceivedBackup
    suspend fun restoreProfile(
        install: CemuInstall, backup: ReceivedBackup, games: List<BackupGame>,
        source: String, target: String, includeCommon: Boolean
    ): List<String>
    suspend fun extract(game: CemuTitle, profile: String, consoleProfile: String, includeCommon: Boolean): ReceivedBackup
    suspend fun restore(backup: ReceivedBackup, game: BackupGame, source: String, target: String): String?
    suspend fun compareVersion(install: CemuInstall, backup: ReceivedBackup, game: BackupGame,
                               source: String, target: String): SaveVersionComparison
}

internal data class EmulatorInventory(
    val emulator: WiiUEmulator,
    val installed: Boolean,
    val install: CemuInstall?,
    val accessUnavailable: Boolean = false
)

internal fun detectedEmulators(inventory: List<EmulatorInventory>): List<EmulatorInventory> =
    inventory.filter { it.installed || it.install != null }.distinctBy { it.emulator }
