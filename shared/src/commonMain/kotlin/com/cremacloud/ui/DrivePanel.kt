package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.produceState
import androidx.compose.ui.Alignment
import androidx.compose.ui.graphics.ImageBitmap
import com.cremacloud.core.GameSeedCatalog
import com.cremacloud.core.GameSystem
import com.cremacloud.core.loadGameIcon
import com.cremacloud.core.loadRemoteCoverPreview
import com.cremacloud.core.matchSaveCover
import com.cremacloud.core.offlineCoverTitles
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.Surface
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.horizontalScroll
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.text.style.TextOverflow
import com.cremacloud.ThemeIcon
import com.cremacloud.ThemeIconKind
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import kotlinx.coroutines.flow.first
import com.cremacloud.core.DriveFolderSize
import com.cremacloud.core.formatDriveBytes
import com.cremacloud.core.formatDriveTimeInZone
import com.cremacloud.core.driveTimeZones
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.expandVertically
import androidx.compose.animation.shrinkVertically
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.layout.ContentScale
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cremacloud.core.AccountBackupSummary
import com.cremacloud.core.BackupGame
import com.cremacloud.core.LAN_SAVE_TREE_MIME
import com.cremacloud.core.ReceivedBackup
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.canShareReceivedBackup
import com.cremacloud.core.shareReceivedBackup
import com.cremacloud.core.DriveAccount
import com.cremacloud.core.DriveAuthorization
import com.cremacloud.core.DriveFile
import com.cremacloud.core.driveMiiPng
import com.cremacloud.core.AccountBackups
import com.cremacloud.core.GoogleDrive
import com.cremacloud.core.MAX_DRIVE_FILE_BYTES
import com.cremacloud.core.MAX_DRIVE_SLOT_NOTE
import com.cremacloud.core.DownloadedCover
import com.cremacloud.core.loadCoverPreview
import androidx.compose.runtime.staticCompositionLocalOf
import com.cremacloud.core.rememberDriveAuthorization
import com.cremacloud.core.currentIsoTimestamp
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.TransferHistory
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.testtransfer.PeerTransport
import kotlin.random.Random
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
import com.cremacloud.testtransfer.openSavedFile
import com.cremacloud.testtransfer.pickLocalTestFile
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.launch
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

internal val LocalSaveCovers = staticCompositionLocalOf<List<DownloadedCover>> { emptyList() }

@Composable
internal fun SaveCover(gameName: String, productCode: String? = null, automatic: Boolean = false) {
    val downloaded = LocalSaveCovers.current
    val title = remember(gameName, productCode, downloaded) {
        val existing = downloaded.filter { it.system == GameSystem.WIIU }
            .mapNotNull { cover -> cover.name?.let { com.cremacloud.core.GameTitle(cover.titleId, it, cover.system) } }
        val catalog = existing + GameSeedCatalog.titlesFor(GameSystem.WIIU) + offlineCoverTitles(GameSystem.WIIU)
        productCode?.let { com.cremacloud.core.GameTitle(it, gameName, GameSystem.WIIU) }
            ?: matchSaveCover("${gameName.substringBeforeLast(".zip")}.zip", catalog)
    }
    val cover = remember(title, downloaded) {
        title?.let {
            val id = GameSeedCatalog.coverCatalogId(it.system, it.titleId)
            downloaded.firstOrNull { file -> file.system == it.system && GameSeedCatalog.coverCatalogId(file.system, file.titleId) == id }
        }
    }
    val image by produceState<ImageBitmap?>(null, cover, title, automatic) {
        value = withContext(Dispatchers.IO) {
            cover?.let { loadCoverPreview(it.path) } ?: title?.let {
                (if (automatic) loadRemoteCoverPreview(it) else null) ?: loadGameIcon(it, allowDownload = false)
            }
        }
    }
    val artwork = image
    if (artwork != null) Image(artwork, contentDescription = null, modifier = Modifier.size(width = 52.dp, height = 68.dp))
    else if (automatic) Surface(
        modifier = Modifier.size(width = 52.dp, height = 68.dp),
        shape = androidx.compose.foundation.shape.RoundedCornerShape(8.dp),
        color = MaterialTheme.colorScheme.surfaceVariant
    ) {
        androidx.compose.foundation.layout.Box(contentAlignment = androidx.compose.ui.Alignment.Center) {
            Text(tr("ui_wii_u_0471adc0"), style = MaterialTheme.typography.labelSmall)
        }
    }
}

@Composable
private fun BackupGameHeading(game: BackupGame?, fallback: String) {
    val name = game?.name ?: fallback
    Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
        SaveCover(name.removeSuffix(tr("ui_usb_788827ab")).removeSuffix(tr("ui_consola_7c7737ba")))
        Text(name, style = MaterialTheme.typography.titleMedium)
    }
}

@Composable
internal fun rememberDriveConnection(): DriveConnection {
    val authorization = rememberDriveAuthorization()
    val scope = rememberCoroutineScope()
    return remember(authorization, scope) { DriveConnection(authorization, scope) }
}

internal enum class DriveUploadStatus { UPLOADING, COMPLETE, FAILED }

internal data class DriveUpload(
    val name: String,
    val timestamp: String,
    val device: String,
    val progress: Float = 0f,
    val status: DriveUploadStatus = DriveUploadStatus.UPLOADING,
    val sample: com.cremacloud.core.TransferSample? = null
)

internal data class DriveIncident(val time: String, val reason: String)

internal class DriveConnection(
    private val authorization: DriveAuthorization,
    private val scope: CoroutineScope,
    private val browseFiles: suspend (String, String) -> List<DriveFile> = { token, id -> GoogleDrive.list(token, id) }
) {
    var incident by mutableStateOf<DriveIncident?>(null)
        private set
    private var retryAction: (suspend () -> Unit)? = null
    val canRetryIncident get() = retryAction != null

    fun retryIncident() {
        val action = retryAction ?: return
        perform(block=action)
    }

    fun dismissIncident() {
        if (busy) return
        retryAction = null
        incident = null
    }

    fun saveIncidentLog() {
        val failure = incident ?: return
        scope.launch {
            try {
                val log = "${failure.time}\n${failure.reason}\n".encodeToByteArray()
                val path = GoogleDrive.saveFile("creamcloud-incidencia.txt", "text/plain", log)
                message = tr("ui_registro_guardado_en_ba36b226", path)
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                message = tr("ui_no_se_pudo_guardar_b0e29822")
            }
        }
    }

    var account by mutableStateOf(authorization.savedAccount())
        private set
    private val zoneKey = stringPreferencesKey("drive_time_zone")
    var timeZone by mutableStateOf<String?>(null); private set
    init { scope.launch { timeZone = themeDataStore.data.first()[zoneKey] } }
    fun chooseTimeZone(zone: String?) {
        if (zone != null && zone !in driveTimeZones()) return
        timeZone = zone
        scope.launch { themeDataStore.edit { if (zone == null) it.remove(zoneKey) else it[zoneKey] = zone } }
    }
    private val folderSizes = mutableStateMapOf<String, DriveFolderSize>()
    private fun sizeKey(file: DriveFile) = "${account?.email}|${account?.folderId}|${file.id}"
    fun sizeOf(file: DriveFile): DriveFolderSize? = folderSizes[sizeKey(file)]
    suspend fun scanSize(file: DriveFile) {
        if (!file.isFolder || cachedView || busy || sizeOf(file) != null) return
        val linked = account ?: return
        val key = sizeKey(file)
        val result = try { GoogleDrive.folderSize(authorization.accessToken(linked),file.id) }
            catch (c: CancellationException) { throw c }
            catch (_: Exception) { DriveFolderSize(0,false) }
        if (account == linked) {
            folderSizes[key] = result
            if (folderSizes.size > 120) folderSizes.remove(folderSizes.keys.first())
        }
    }
    var trashResult by mutableStateOf<Triple<String, Boolean?, String? >?>(null); private set
    fun closeTrashResult() { if (trashResult?.second != null) trashResult = null }
    var busy by mutableStateOf(false)
        private set
    var message by mutableStateOf("")
        private set
    var downloadingFilename by mutableStateOf<String?>(null)
        private set
    private val _upload = MutableStateFlow<DriveUpload?>(null)
    val upload = _upload.asStateFlow()
    private val _downloadingSample = MutableStateFlow<com.cremacloud.core.TransferSample?>(null)
    val downloadingSample = _downloadingSample.asStateFlow()

    var files by mutableStateOf<List<DriveFile>?>(null)
        private set
    val currentDriveGameName: String? get() = folderPath.lastOrNull()?.name
    private var folderPath by mutableStateOf<List<DriveFile>>(emptyList())
    private val cachedFolders = linkedMapOf<String, List<DriveFile>>()
    var cachedView by mutableStateOf(false)
        private set

    private suspend fun readFolder(linked: DriveAccount, id: String): List<DriveFile> {
        val key = linked.folderId + ":" + id
        return try {
            val next = browseFiles(authorization.accessToken(linked), id)
            cachedFolders.remove(key)
            cachedFolders[key] = next
            if (cachedFolders.size > 20) cachedFolders.remove(cachedFolders.keys.first())
            cachedView = false
            next
        } catch (exception: CancellationException) {
            throw exception
        } catch (exception: Exception) {
            val saved = cachedFolders[key] ?: throw exception
            cachedView = true
            saved
        }
    }

    suspend fun inspectMetadata(file: DriveFile): DriveFile {
        if (cachedView) return file
        val linked = account ?: return file
        return GoogleDrive.readMetadata(authorization.accessToken(linked), file)
    }

    suspend fun inspectFolder(folder: DriveFile): List<DriveFile> {
        require(folder.isFolder && !folder.isSaveFolder && files.orEmpty().any { it.id == folder.id })
        val linked = checkNotNull(account)
        return browseFiles(authorization.accessToken(linked), folder.id)
    }

    var received by mutableStateOf<List<ReceivedBackup>>(emptyList())
        private set

    private val ingested = mutableSetOf<String>()

    suspend fun ingestTransfers(records: List<TransferredFileRecord>) {
        var changed = false
        for (record in records) {
            if (record.id in ingested) continue
            try {
                changed = ReceivedBackups.ingestLan(record) || changed
                ingested += record.id
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                // El historial general conserva los archivos que no son respaldos válidos.
            }
        }
        if (changed) received = ReceivedBackups.list()
    }

    var lanIssue by mutableStateOf<String?>(null)
        private set

    fun sendBackup(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>,
                   send: suspend (PickedTestFile) -> Unit) {
        scope.launch {
            try {
                sendBackupOverLan(backup, game, profiles, send)
                message = tr("ui_respaldo_procesado_por_lan_c4c409b0")
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (failure: Exception) {
                message = lanIssue ?: tr("ui_no_se_pudo_enviar_50e23670")
            }
        }
    }

    suspend fun sendBackupOverLan(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>,
                                  send: suspend (PickedTestFile) -> Unit) {
        lanIssue = null
        try {
            if(game != null) check(profiles.isNotEmpty() && profiles.all { id -> game.profiles.any { it.id==id } }) {
                tr("drive5_select_profiles")
            }
            val bytes = ReceivedBackups.tree(backup.id, game, profiles)
            val rawName = (game?.name ?: backup.name).removeSuffix(".zip")
            val safeName = rawName.map { char ->
                if (char.isISOControl() || char in "<>:\"/\\|?*") '_' else char
            }.joinToString("").trim(' ', '.').take(120).trimEnd(' ', '.')
            var name = safeName.ifBlank { game?.id ?: "Partida Wii U" }
            while (name.encodeToByteArray().size > 120) name = name.dropLast(1)
            name = name.trimEnd { it.isHighSurrogate() || it == '.' || it == ' ' }
            send(PickedTestFile(name, LAN_SAVE_TREE_MIME, bytes))
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            lanIssue = tr("ui_lan_7e35e4f7", failure.message ?: tr("ui_no_se_pudo_enviar_7cf5522a"))
            throw failure
        }
    }

    suspend fun loadReceived() { received = ReceivedBackups.list() }

    fun importBackup() = perform {
        val file = pickLocalTestFile() ?: return@perform
        check(file.filename.endsWith(".zip", true)) { tr("ui_selecciona_un_respaldo_zip_874b10c2") }
        ReceivedBackups.add(file.filename, file.bytes, "Este dispositivo", "Importado", null)
        received = ReceivedBackups.list()
        message = tr("ui_respaldo_disponible_en_recibidos_eb61d5da")
    }

    fun deleteBackup(backup: ReceivedBackup) = perform {
        ReceivedBackups.remove(backup.id)
        received = ReceivedBackups.list()
        message = tr("ui_copia_local_quitada_d2d855d9")
    }

    fun exportBackup(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>, share: Boolean = false) = perform {
        if(game != null) check(profiles.isNotEmpty() && profiles.all { id -> game.profiles.any { it.id==id } }) {
            tr("drive5_select_profiles")
        }
        if (!share) {
            val folder = ReceivedBackups.exportFolder(backup, game, profiles)
            message = tr("ui_carpeta_exportada_en_db641041", folder)
            return@perform
        }
        val original = ReceivedBackups.bytes(backup.id)
        val bytes = if (game == null) original else ReceivedBackups.select(original, game, profiles)
        val path = GoogleDrive.saveFile(backup.name.replace(Regex("(?i)\\.zip$"), "") + ".zip", "application/zip", bytes)
        message = if (share && shareReceivedBackup(path)) tr("ui_respaldo_listo_para_compartir_8ed74d87") else tr("ui_respaldo_exportado_en_cbe58eee", path)
    }

    suspend fun exportSaveZip(backup: ReceivedBackup) {
        val bytes = ReceivedBackups.bytes(backup.id)
        val name = backup.name.replace(Regex("(?i)\\.zip$"), "") + ".zip"
        val path = GoogleDrive.saveFile(name, "application/zip", bytes)
        message = if (shareReceivedBackup(path)) tr("ui_zip_listo_para_compartir_f4d648fc") else tr("ui_zip_guardado_en_1cd4ce84", path)
    }

    /** Sube una partida ya extraída (de emulador o recibida) a la carpeta Saves de Drive. */
    fun uploadSaveToDrive(backup: ReceivedBackup, device: String) {
        val game = backup.games.firstOrNull() ?: run {
            message = tr("ui_el_respaldo_no_contiene_b2299b17")
            return
        }
        val profiles = game.profiles.map { it.id }.toSet()
        uploadSlot(backup, game, profiles, null, "", updateExisting = false, replaceAll = false, device = device)
    }

    /** Sube una cuenta (ZIP de cuenta Wii U) a Drive, en la carpeta Cuentas. */
    fun uploadAccountToDrive(name: String, bytes: ByteArray, device: String = "Cream Cloud") = perform(retryable=false) {
        val linked = account ?: return@perform
        validateSize(bytes)
        check(AccountBackups.isAccountArchive(bytes)) { tr("core_account_zip_missing") }
        pendingAccountUpload = Triple(linked,PickedTestFile(name,"application/zip",bytes),device)
    }

    fun uploadSlot(
        backup: ReceivedBackup, game: BackupGame, profiles: Set<String>, name: String?, note: String,
        updateExisting: Boolean, replaceAll: Boolean, device: String
    ) = perform {
        val linked = account ?: return@perform
        val token = authorization.accessToken(linked)
        val marker = " [${game.id}]"
        val saves = ensureDriveFolder(token, linked.folderId, "Saves", device)
        val existing = (GoogleDrive.list(token, saves.id) + GoogleDrive.list(token, linked.folderId))
            .filter { it.isFolder && (it.name.equals(game.name, true) || it.name.endsWith(marker, true)) }
        val folder = existing.firstOrNull() ?: ensureDriveFolder(token, saves.id, game.name.take(100), device)
        val slots = GoogleDrive.list(token, folder.id)
        val assigned = name?.trim()?.replace(Regex("(?i)\\.zip$"), "")?.trim()?.takeIf { it.isNotEmpty() }
            ?: generateSequence(1) { it + 1 }.map { "Slot $it" }
                .first { candidate -> slots.none { it.name.removeSuffix(".zip").equals(candidate, true) } }
        check(assigned.length <= 100 && assigned.none { it in "/\\\\:" || it.isISOControl() }) { tr("ui_el_nombre_del_slot_54654a01") }
        val matches = slots.filter { it.name.trim().replace(Regex("(?i)\\.zip$"), "").trim().equals(assigned, true) }
        check(matches.size <= 1) { tr("ui_drive_tiene_slots_duplicados_56a180f4") }
        val previous = matches.singleOrNull()?.let { GoogleDrive.readMetadata(token, it) }
        check(!updateExisting || previous != null) { tr("ui_no_se_encontro_ese_4abeed98") }
        check(updateExisting || previous == null) { tr("ui_ya_existe_un_slot_65fb1f2a") }
        val addition = ReceivedBackups.tree(backup.id, game, profiles)
        val payload = if (previous == null || replaceAll) addition else ReceivedBackups.merge(
            if (previous.isSaveFolder) GoogleDrive.fetchSaveFolder(token, previous.id) else GoogleDrive.download(token, previous.id),
            addition, game.copy(profiles = game.profiles.filter { it.id in profiles })
        )
        val description = note.trim().takeIf { it.isNotEmpty() } ?: previous?.note
        check(note.length <= MAX_DRIVE_SLOT_NOTE) { tr("ui_la_nota_supera_el_c27bcaa4") }
        GoogleDrive.placeSaveFolder(token, folder.id, assigned, game.id, device,
            currentIsoTimestamp(), payload, description, previous)
        if (previous != null) {
            // A lost reply can mean Drive already trashed the old slot. Keep the completed replacement.
            GoogleDrive.trash(token, previous.id)
        }
        recordDriveTransfer("${game.name} · $assigned", LAN_SAVE_TREE_MIME, payload.size, "Saves")
        message = tr("ui_guardado_en_drive_573e4bc9", assigned)
        folderSizes.clear(); cachedFolders.clear()
        files = GoogleDrive.list(token, currentFolder(linked.folderId))
    }

    private suspend fun ensureDriveFolder(token: String, parent: String, name: String, device: String): DriveFile {
        fun find(files: List<DriveFile>) = files.firstOrNull { it.isFolder && it.name.equals(name, true) }
        find(GoogleDrive.list(token,parent))?.let { return it }
        GoogleDrive.createFolder(token,parent,name,device)
        return find(GoogleDrive.list(token,parent)) ?: error(tr("ui_no_se_pudo_abrir_30dd6720", name))
    }

    private var rootFolders by mutableStateOf<List<DriveFile>>(emptyList())
    val libraryLocations: List<DriveFile> get() = listOf("Saves", "Cuentas", "Multimedia", "Debug").mapNotNull { label ->
        rootFolders.singleOrNull { it.isFolder && it.name.equals(label, ignoreCase = true) }
    }

    fun goToLocation(location: DriveFile) {
        val verified = libraryLocations.singleOrNull { it.id == location.id } ?: return
        if (folderPath.firstOrNull()?.id != verified.id || folderPath.size != 1) navigate(listOf(verified))
    }

    val folderTrail: List<DriveFile> get() = folderPath
    val browseKey: String get() = folderPath.lastOrNull()?.id ?: account?.folderId.orEmpty()
    val browseError: String? get() = incident?.reason?.takeIf { !busy && it == message }
    val insideSubfolder: Boolean get() = folderPath.isNotEmpty()


    fun link() = perform {
        val token = authorization.signIn() ?: return@perform
        val linked = GoogleDrive.prepareAccount(token)
        authorization.rememberAccount(linked)
        account = linked
        folderSizes.clear(); cachedFolders.clear(); trashResult = null; pendingAccountUpload = null
        message = tr("ui_cuenta_vinculada_tu_carpeta_45642e62")
        folderPath = emptyList()
        rootFolders = emptyList()
        files = GoogleDrive.list(token, linked.folderId).also { rootFolders = it }
    }

    fun unlink() = perform {
        if (account == null) return@perform
        try {
            authorization.signOut()
            message = tr("ui_cuenta_desvinculada_6a9679a2")
        } finally {
            account = authorization.savedAccount()
            files = null
            cachedFolders.clear()
            folderSizes.clear(); trashResult = null; pendingAccountUpload = null
            cachedView = false
            rootFolders = emptyList()
            _upload.value = null
            folderPath = emptyList()
        }
    }

    fun refresh() = perform {
        folderSizes.clear()
        val linked = account ?: return@perform
        try {
            val profile=GoogleDrive.refreshProfile(authorization.accessToken(linked),linked)
            authorization.rememberProfile(profile)
            if(account==linked) account=profile
        } catch(c:CancellationException) { throw c } catch(_:Exception) { /* retain cached profile; browse still works */ }
        files = readFolder(linked, currentFolder(linked.folderId)).also {
            if (folderPath.isEmpty()) rootFolders = it
        }
    }

    fun openFolder(folder: DriveFile) {
        if (folder.isFolder && files.orEmpty().any { it.id == folder.id && it.isFolder } &&
            folderPath.none { it.id == folder.id } && account?.folderId != folder.id) {
            navigate(folderPath + folder)
        }
    }

    fun goUp() = goToAncestor(folderPath.lastIndex)

    fun goToAncestor(depth: Int) {
        if (depth in 0 until folderPath.size) navigate(folderPath.take(depth))
    }

    private fun navigate(path: List<DriveFile>) = perform {
        val linked = account ?: return@perform
        val next = readFolder(linked, path.lastOrNull()?.id ?: linked.folderId)
        folderPath = path
        files = next
        if (path.isEmpty()) rootFolders = next
    }

    var pendingAccountUpload by mutableStateOf<Triple<DriveAccount, PickedTestFile, String>?>(null); private set
    fun cancelAccountUpload() { pendingAccountUpload = null }
    fun confirmAccountUpload(includeOnline: Boolean) {
        val request=pendingAccountUpload ?: return
        pendingAccountUpload=null
        perform(retryable=false) {
            check(account==request.first) { tr("drive5_trash_changed") }
            val prepared=AccountBackups.prepareExport(request.second.bytes,includeOnline)
            uploadPicked(request.first,PickedTestFile(request.second.filename,request.second.mimeType,prepared),request.third,true)
        }
    }
    fun upload(deviceName: String) = perform(retryable=false) {
        val linked = account ?: return@perform
        val file = pickLocalTestFile() ?: return@perform
        validateSize(file.bytes)
        val isAccount=file.filename.endsWith(".zip",true) && AccountBackups.isAccountArchive(file.bytes)
        if(isAccount) {
            pendingAccountUpload=Triple(linked,file,deviceName)
            return@perform
        }
        uploadPicked(linked,file,deviceName,false)
    }
    private suspend fun uploadPicked(linked:DriveAccount,file:PickedTestFile,deviceName:String,isAccount:Boolean) {
        check(account==linked) { tr("drive5_trash_changed") }
        val folder = currentFolder(linked.folderId)
        val start = DriveUpload(file.filename, currentIsoTimestamp(), deviceName)
        _upload.value = start
        var destinationLibrary = "Multimedia"
        val token = try {
            authorization.accessToken(linked).also { access ->
                val games = if (file.filename.endsWith(".zip", true))
                    runCatching { ReceivedBackups.inspect(file.bytes) }.getOrDefault(emptyList()) else emptyList()
                if (isAccount) {
                    destinationLibrary = "Cuentas"
                    val accounts = ensureDriveFolder(access, linked.folderId,"Cuentas",deviceName)
                    GoogleDrive.placeAccountFolder(access,accounts.id,file.filename,deviceName,start.timestamp,file.bytes) {
                        fraction -> _upload.update { it?.copy(progress = (fraction*0.95f).coerceIn(0f,0.95f)) }
                    }
                } else if (games.isNotEmpty()) {
                    destinationLibrary = "Saves"
                    val saves = ensureDriveFolder(access, linked.folderId, "Saves", deviceName)
                    val group = ensureDriveFolder(access, saves.id, games.singleOrNull()?.name?.take(100) ?: "Respaldo múltiple", deviceName)
                    val existing = GoogleDrive.list(access, group.id)
                    val name = generateSequence(1) { it + 1 }.map { "Slot $it" }
                        .first { candidate -> existing.none { it.name.removeSuffix(".zip").equals(candidate, true) } }
                    GoogleDrive.placeSaveFolder(access, group.id, name, games.first().id, deviceName, start.timestamp, file.bytes)
                } else {
                    val debugDay = com.cremacloud.core.debugReportDay(file.filename, file.bytes)
                    val media = if (debugDay != null) {
                        destinationLibrary = "Debug/$debugDay"
                        val parent = ensureDriveFolder(access, linked.folderId, "Debug", deviceName)
                        ensureDriveFolder(access, parent.id, debugDay, deviceName)
                    } else ensureDriveFolder(access, linked.folderId, "Multimedia", deviceName)
                    val meter = com.cremacloud.core.TransferMeter()
                    GoogleDrive.upload(access, media.id, file.filename, file.mimeType, file.bytes, start.device, start.timestamp) { fraction ->
                        val scaled = (fraction * 0.95f).coerceIn(0f, 0.95f)
                        val moved = (fraction.coerceIn(0f, 1f).toDouble() * file.bytes.size).toLong()
                        val sample = meter.sample(moved, file.bytes.size.toLong(), force = fraction >= 1f)
                        if (sample != null) _upload.update { it?.copy(progress = scaled, sample = sample) }
                    }
                }
            }
        } catch (cancelled: CancellationException) {
            _upload.value = null
            throw cancelled
        } catch (failure: Exception) {
            _upload.update { it?.copy(status = DriveUploadStatus.FAILED) }
            throw failure
        }
        recordDriveTransfer(
            file.filename, file.mimeType, file.bytes.size,
            destinationLibrary
        )
        _upload.update { it?.copy(progress = 1f, status = DriveUploadStatus.COMPLETE) }
        folderSizes.clear(); cachedFolders.clear()
        files = GoogleDrive.list(token, folder)
    }

    fun newFolder(name: String, deviceName: String) = mutate(tr("ui_carpeta_creada_c4d0de68")) { token, folder ->
        GoogleDrive.createFolder(token, folder, name, deviceName)
    }

    fun rename(file: DriveFile, name: String) = mutate(tr("ui_nombre_actualizado_ef700bd2")) { token, folder ->
        val renamed = if (folderPath.lastOrNull()?.name?.matches(Regex(".* \\[([0-9a-fA-F]{16})\\]")) == true &&
            file.name.endsWith(".zip", true)) {
            val stem = name.trim().replace(Regex("(?i)\\.zip$"), "").trim()
            check(stem.isNotEmpty() && stem.length <= 100 && stem.none { it in "/\\\\:" || it.isISOControl() }) {
                tr("ui_el_nombre_del_slot_54654a01")
            }
            "$stem.zip"
        } else name.trim()
        check(GoogleDrive.list(token, folder).none { it.id != file.id && it.name.trim().equals(renamed, true) }) {
            tr("ui_ya_existe_ese_nombre_3764e72a")
        }
        GoogleDrive.rename(token, file.id, renamed)
    }

    fun trash(file: DriveFile) {
        val linked = account ?: return
        val parent = currentFolder(linked.folderId)
        if (busy || cachedView || files.orEmpty().none { it.id == file.id && it.canTrash }) return
        trashResult = Triple(file.name,null,null)
        perform(retryable=false) {
            try {
                check(account == linked && parent == currentFolder(linked.folderId)) { tr("drive5_trash_changed") }
                GoogleDrive.trash(authorization.accessToken(linked),file.id)
                // Receipt verified. A failure to reload the list cannot turn the completed operation into error.
                folderSizes.clear(); cachedFolders.clear()
                files = files.orEmpty().filterNot { it.id == file.id }
                if (folderPath.isEmpty()) rootFolders = files.orEmpty()
                trashResult = Triple(file.name,true,null)
                message = tr("ui_movido_a_la_papelera_3745ff22")
            } catch (c: CancellationException) { throw c }
            catch (e: Exception) {
                trashResult = Triple(file.name,false,e.message ?: tr("drive5_trash_receipt"))
                throw e
            }
        }
    }

    fun replace(file: DriveFile, deviceName: String) = perform {
        val linked = account ?: return@perform
        val replacement = pickLocalTestFile() ?: return@perform
        validateSize(replacement.bytes)
        check(!AccountBackups.isAccountArchive(replacement.bytes)) { tr("drive5_online_choice_warning") }
        val token = authorization.accessToken(linked)
        GoogleDrive.replace(token, file, replacement.mimeType, replacement.bytes, currentIsoTimestamp(), deviceName)
        recordDriveTransfer(file.name, replacement.mimeType, replacement.bytes.size, "Multimedia")
        message = tr("ui_contenido_reemplazado_05e13f4f")
        folderSizes.clear(); cachedFolders.clear()
        files = GoogleDrive.list(token, currentFolder(linked.folderId))
    }

    fun download(file: DriveFile, open: Boolean = false) = perform {
        val linked = account ?: return@perform
        _downloadingSample.value = null
        downloadingFilename = file.name
        try {
            val token = authorization.accessToken(linked)
            val sourceFile = GoogleDrive.readMetadata(token, file)
            if (sourceFile.isSaveFolder) {
                val tree = GoogleDrive.fetchSaveFolder(token, sourceFile.id)
                val backup = ReceivedBackups.addTree(sourceFile.name, tree, sourceFile.uploadedFrom ?: "Cuenta de Google Drive",
                    tr("ui_google_drive_07c2964c"), sourceFile.uploadedAt ?: sourceFile.driveCreatedAt)
                sourceFile.note?.let { ReceivedBackups.setNote(backup.id, it) }
                received = ReceivedBackups.list()
                message = tr("ui_respaldo_disponible_en_recibidos_eb61d5da")
                return@perform
            }
            check(!sourceFile.isFolder) { tr("ui_abre_la_carpeta_para_b86315c2") }
            val bytes = GoogleDrive.download(token, file.id) { _downloadingSample.value = it }
            if (file.name.endsWith(".zip", true)) {
                val backup = ReceivedBackups.add(file.name, bytes, file.uploadedFrom ?: "Cuenta de Google Drive", tr("ui_google_drive_07c2964c"), file.uploadedAt ?: file.driveCreatedAt)
                file.note?.let { ReceivedBackups.setNote(backup.id, it) }
                received = ReceivedBackups.list()
                message = tr("ui_respaldo_disponible_en_recibidos_eb61d5da")
            } else {
                val path = GoogleDrive.saveFile(file.name, file.mimeType, bytes)
                recordDriveTransfer(file.name, file.mimeType, bytes.size, com.cremacloud.core.debugReportDay(file.name,bytes)?.let { "Debug/$it" } ?: "Multimedia", path, file.uploadedFrom)
                message = if (open && openSavedFile(path)) tr("ui_archivo_abierto_24faa7d3") else tr("ui_archivo_guardado_en_2240e208", path)
            }
        } finally {
            downloadingFilename = null
            _downloadingSample.value = null
        }
    }

    private suspend fun recordDriveTransfer(
        name: String, mime: String, size: Int, category: String, path: String? = null, source: String? = null
    ) {
        val timestamp = currentIsoTimestamp()
        TransferHistory.record(TransferredFileRecord(
            id = "drive:$timestamp:${Random.nextLong()}", filename = name, mimeType = mime,
            sizeBytes = size, sha256 = "", sha256Valid = false,
            direction = if (path == null) TransferDirection.SENT_TO_SERVER else TransferDirection.DOWNLOADED_FROM_SERVER,
            peerName = tr("ui_google_drive_07c2964c"), savedPath = path, previewBytes = null, timestamp = timestamp,
            peerDeviceName = source, transport = PeerTransport.DRIVE, storageCategory = category
        ))
    }

    private fun currentFolder(root: String) = folderPath.lastOrNull()?.id ?: root

    private fun validateSize(bytes: ByteArray) {
        check(bytes.size <= MAX_DRIVE_FILE_BYTES) { tr("ui_el_archivo_supera_los_490212dd") }
    }

    private fun mutate(success: String, action: suspend (String, String) -> Unit) = perform {
        val linked = account ?: return@perform
        val folder = currentFolder(linked.folderId)
        val token = authorization.accessToken(linked)
        action(token, folder)
        folderSizes.clear(); cachedFolders.clear()
        message = success
        files = GoogleDrive.list(token, folder).also { if (folderPath.isEmpty()) rootFolders = it }
    }

    private fun perform(retryable: Boolean = true, block: suspend () -> Unit) {
        if (busy) return
        busy = true
        message = ""
        scope.launch {
            try {
                block()
                if (retryAction === block) {
                    retryAction = null
                    incident = null
                }
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (failure: Exception) {
                message = if (failure is IllegalStateException) failure.message ?: tr("ui_no_se_pudo_completar_5f98e8c0")
                    else tr("ui_no_se_pudo_completar_2cc41b27")
                retryAction = if(retryable) block else null
                incident = DriveIncident(currentIsoTimestamp(), message)
            } finally {
                busy = false
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun DriveAccountControls(connection: DriveConnection, onOpenBackups: (() -> Unit)? = null) {
    val account = connection.account
    var confirmUnlink by remember { mutableStateOf(false) }
    var confirmChange by remember { mutableStateOf(false) }
    if (account == null) {
        Text(
            tr("ui_vincula_tu_cuenta_para_7b609c37"),
            style = MaterialTheme.typography.bodyMedium
        )
        Button(onClick = connection::link, enabled = !connection.busy) { Text(tr("ui_vincular_google_drive_228ba730")) }
    } else {
        Row(verticalAlignment=Alignment.CenterVertically, horizontalArrangement=Arrangement.spacedBy(12.dp)) {
            val photo by produceState<ImageBitmap?>(null,account) {
                value = GoogleDrive.profilePhoto(account)?.let { decodeImagePreviewOrNull(it,"profile.jpg","image/jpeg") }
            }
            if(photo != null) MiiPortrait(photo!!,account.displayName ?: account.email,
                Modifier.size(56.dp).clip(RoundedCornerShape(28.dp)))
            else Box(Modifier.size(56.dp).clip(RoundedCornerShape(28.dp)).background(MaterialTheme.colorScheme.secondaryContainer),
                contentAlignment=Alignment.Center) { Text(initialsOf(account.displayName ?: account.email)) }
            Column(Modifier.weight(1f)) {
                Text(account.displayName ?: account.email,style=MaterialTheme.typography.titleMedium)
                if(account.displayName != null) Text(account.email,style=MaterialTheme.typography.bodySmall)
            }
        }
        Text(tr("ui_carpeta_de_respaldos_creamcloud_bd572178"), style = MaterialTheme.typography.bodyMedium)
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if (onOpenBackups != null) {
                Button(onClick = onOpenBackups) { Text(tr("ui_ver_archivos_c93776d9")) }
            }
            OutlinedButton(onClick={confirmChange=true},enabled=!connection.busy) { Text(tr("drive5_change_account")) }
            OutlinedButton(
                onClick = { confirmUnlink = true },
                enabled = !connection.busy
            ) { Text(tr("ui_desvincular_cuenta_9d75223f")) }
        }
    }
    DriveZoneSetting(connection)
    if (confirmChange && account != null) AlertDialog(onDismissRequest={confirmChange=false},
        title={Text(tr("drive5_change_account"))},text={Text(tr("drive5_change_account_confirm"))},
        confirmButton={TextButton(onClick={confirmChange=false;connection.link()}){Text(tr("drive5_change_account"))}},
        dismissButton={TextButton(onClick={confirmChange=false}){Text(tr("ui_cancelar_c111e0ab"))}})
    if (connection.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
    if (connection.message.isNotEmpty()) SelectionContainer { Text(connection.message) }
    if (confirmUnlink && account != null) {
        AlertDialog(
            onDismissRequest = { confirmUnlink = false },
            title = { Text(tr("ui_desvincular_google_drive_02a66650")) },
            text = { Text(tr("ui_la_cuenta_se_desvinculara_bd068cc8")) },
            confirmButton = {
                TextButton(onClick = {
                    confirmUnlink = false
                    connection.unlink()
                }) { Text(tr("ui_desvincular_cfb7f146")) }
            },
            dismissButton = { TextButton(onClick = { confirmUnlink = false }) { Text(tr("ui_cancelar_c111e0ab")) } }
        )
    }
}

@Composable private fun DriveZoneSetting(connection: DriveConnection) {
    var expanded by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    val zones=remember { driveTimeZones() }
    Text(tr("drive5_timezone"),style=MaterialTheme.typography.titleSmall)
    OutlinedButton(onClick={expanded=true}) { Text(connection.timeZone ?: tr("drive5_zone_system")) }
    if(expanded) AlertDialog(onDismissRequest={expanded=false},title={Text(tr("drive5_timezone"))},
        text={Column(Modifier.heightIn(max=360.dp).verticalScroll(rememberScrollState())) {
            OutlinedTextField(query,{query=it},label={Text(tr("drive5_zone_search"))},singleLine=true)
            TextButton(onClick={connection.chooseTimeZone(null);expanded=false}) { Text(tr("drive5_zone_system")) }
            zones.filter { it.contains(query,ignoreCase=true) }.take(100).forEach { zone ->
                TextButton(onClick={connection.chooseTimeZone(zone);expanded=false}) { Text(zone) }
            }
        }},confirmButton={TextButton(onClick={expanded=false}){Text(tr("ui_cerrar_4b0816bb"))}})
}

@Composable private fun driveFileSizeLabel(file: DriveFile, connection: DriveConnection): String {
    val aggregate = connection.sizeOf(file)
    return if (!file.isFolder) file.sizeBytes?.let(::formatDriveBytes) ?: tr("ui_no_disponible_9def5fe2")
    else if (aggregate != null) {
        if (aggregate.complete) formatDriveBytes(aggregate.bytes)
        else if (aggregate.bytes > 0) tr("drive5_size_partial",formatDriveBytes(aggregate.bytes))
        else tr("ui_no_disponible_9def5fe2")
    } else if (connection.cachedView) tr("ui_no_disponible_9def5fe2") else tr("drive5_size_scanning")
}

internal fun orderedDriveFiles(files: List<DriveFile>): List<DriveFile> =
    files.sortedWith(compareBy<DriveFile> { !it.isFolder }.thenBy { it.name.lowercase() }.thenBy { it.id })

@Composable
internal fun DrivePanel(
    connection: DriveConnection, deviceName: String, mobile: Boolean = false, onOpenReceived: () -> Unit
) {
    var section by remember { mutableStateOf(0) }
    val account = connection.account
    val palette = MaterialTheme.colorScheme
    val browsing = section != 2 && account != null
    val backEnabled = browsing && connection.insideSubfolder && !connection.busy
    val scrollPositions = rememberSaveableStateHolder()
    com.cremacloud.core.PlatformBackHandler(enabled = backEnabled) { connection.goUp() }
    Column(
        Modifier.fillMaxSize().onPreviewKeyEvent { event ->
            if (backEnabled && event.type == KeyEventType.KeyDown && event.isAltPressed &&
                event.key == Key.DirectionLeft) {
                connection.goUp()
                true
            } else false
        },
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Surface(
            modifier = Modifier.fillMaxWidth(), color = palette.secondaryContainer,
            contentColor = palette.onSecondaryContainer, shape = RoundedCornerShape(20.dp)
        ) {
            Column(Modifier.padding(horizontal = 17.dp, vertical = 13.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    InteriorGlyph(InteriorIcon.GOOGLE_DRIVE, Modifier.size(28.dp))
                    Text(tr("ui_google_drive_07c2964c"), style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
                }
                Text(account?.email ?: tr("ui_vincula_tu_cuenta_para_61623160"),
                    style = MaterialTheme.typography.bodyMedium, maxLines = 1,
                    overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis)
            }
        }
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            listOf(tr("ui_biblioteca_497ac5c1"), tr("ui_cuenta_f431c800")).forEachIndexed { index, label ->
                val destination = if (index == 0) 0 else 2
                FilterChip(
                    selected = section == destination, onClick = { section = destination }, label = { Text(label) }
                )
            }
            Spacer(Modifier.weight(1f))
            TextButton(onClick = onOpenReceived, modifier = Modifier.align(Alignment.CenterVertically)) {
                Text(tr("ui_recibidos_79e752e3"))
            }
        }
        if (browsing) DriveBreadcrumbs(connection, mobile)
        var detailId by remember(account, connection.browseKey) { mutableStateOf<String?>(null) }
        var expandedDetail by remember(account, connection.browseKey) { mutableStateOf(false) }
        val listedDetail = connection.files.orEmpty().firstOrNull { it.id == detailId }
        val resolvedDetail by produceState<DriveFile?>(listedDetail, listedDetail, connection.cachedView) {
            value = listedDetail
            if (listedDetail != null && !connection.cachedView)
                value = try {
                    connection.inspectMetadata(listedDetail)
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (_: Exception) { listedDetail }
        }
        val detailFile = resolvedDetail?.takeIf { it.id == listedDetail?.id } ?: listedDetail
        if (expandedDetail && detailFile != null) DriveFileDialog(connection, detailFile) { expandedDetail = false }
        val browser: @Composable androidx.compose.foundation.layout.ColumnScope.(Boolean) -> Unit = { inlineDetails ->
            key(section, account?.folderId) {
                val empty = browsing && !connection.busy && connection.browseError == null &&
                    connection.files?.isEmpty() == true
                scrollPositions.SaveableStateProvider(if (browsing) connection.browseKey else "drive-account") {
                    Column(
                        Modifier.fillMaxWidth().weight(1f)
                            .then(if (empty) Modifier else Modifier.verticalScroll(rememberScrollState())),
                        verticalArrangement = Arrangement.spacedBy(12.dp)
                    ) {
                        DriveSection(section, connection, deviceName, mobile,
                            detailFile.takeIf { inlineDetails }) { file, advanced ->
                            detailId = file.id
                            expandedDetail = advanced
                        }
                        if (empty) Box(Modifier.fillMaxWidth().weight(1f), contentAlignment = Alignment.Center) {
                            DesktopFilesEmpty(tr("ui_carpeta_vacia_48570206"), tr("ui_usa_nueva_carpeta_para_28493b88"))
                        }
                    }
                }
            }
        }
        BoxWithConstraints(Modifier.fillMaxWidth().weight(1f).padding(bottom = if (mobile) 12.dp else 0.dp)) {
            val wide = !mobile && browsing && maxWidth >= 900.dp
            if (wide) {
                Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    GlassSurface(Modifier.widthIn(min = 148.dp, max = 180.dp)) {
                        Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            Text(tr("ui_ubicaciones_f692b574"), style = MaterialTheme.typography.titleSmall)
                            DriveLocations(connection)
                        }
                    }
                    Column(Modifier.weight(1f).fillMaxSize()) { browser(false) }
                    GlassSurface(Modifier.width(220.dp).fillMaxSize()) {
                        Column(Modifier.verticalScroll(rememberScrollState()).padding(12.dp),
                            verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            Text(tr("ui_detalles_b1bb8ea5"), style = MaterialTheme.typography.titleSmall)
                            if (detailFile != null) {
                                DriveFileMetadata(detailFile,connection)
                                TextButton(onClick = { expandedDetail = true }) { Text(tr("ui_ver_detalles_3eb6d473")) }
                            } else Text(connection.folderTrail.lastOrNull()?.name ?: tr("ui_creamcloud_e6c7525f"))
                            if (!connection.busy) connection.files?.let { entries ->
                                Text(tr("ui_carpetas_archivos_3e79d16f", entries.count { it.isFolder }, entries.count { !it.isFolder }),
                                    style = MaterialTheme.typography.bodySmall)
                            }
                        }
                    }
                }
            } else {
                Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    if (browsing && connection.libraryLocations.isNotEmpty()) DriveLocations(connection)
                    browser(true)
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun DriveLocations(connection: DriveConnection) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        TextButton(enabled = connection.insideSubfolder && !connection.busy,
            onClick = { connection.goToAncestor(0) }) { Text(tr("ui_creamcloud_e6c7525f")) }
        connection.libraryLocations.forEach { folder ->
            FilterChip(
                selected = connection.folderTrail.firstOrNull()?.id == folder.id,
                enabled = !connection.busy,
                onClick = { connection.goToLocation(folder) },
                label = { Text(when {
                    folder.name.equals("Saves", true) -> tr("ui_partidas_64f94394")
                    folder.name.equals("Cuentas", true) -> tr("ui_cuentas_dbda7d8b")
                    folder.name.equals("Multimedia", true) -> tr("ui_multimedia_82dabd0b")
                    else -> folder.name
                }) }
            )
        }
    }
}

@Composable
private fun DriveBreadcrumbs(connection: DriveConnection, mobile: Boolean) {
    val trail = connection.folderTrail
    val name = trail.lastOrNull()?.name ?: tr("ui_creamcloud_e6c7525f")
    val route = (listOf(tr("ui_creamcloud_e6c7525f")) + trail.map { it.name }).joinToString(" / ")
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val wide = maxWidth >= 600.dp
        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
            if (wide && trail.isNotEmpty()) {
                val scroll = rememberScrollState()
                LaunchedEffect(route, scroll.maxValue) { scroll.scrollTo(scroll.maxValue) }
                Row(Modifier.horizontalScroll(scroll), verticalAlignment = Alignment.CenterVertically) {
                    (listOf(tr("ui_creamcloud_e6c7525f")) + trail.dropLast(1).map { it.name }).forEachIndexed { depth, ancestor ->
                        TextButton(enabled = !connection.busy, onClick = { connection.goToAncestor(depth) }) {
                            Text(ancestor)
                        }
                        Text("/", color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
            }
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                if (trail.isNotEmpty()) {
                    TextButton(enabled = !connection.busy, onClick = connection::goUp) { Text(tr("ui_atras_0e715a72")) }
                }
                ThemeIcon(ThemeIconKind.DRIVE, Modifier.size(22.dp), MaterialTheme.colorScheme.primary)
                Text(name, Modifier.weight(1f).semantics { contentDescription = tr("ui_carpeta_actual_53223e9c", route) },
                    style = MaterialTheme.typography.titleLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (mobile) {
                    IconButton(
                        enabled = !connection.busy, onClick = connection::refresh,
                        modifier = Modifier.size(48.dp).semantics { contentDescription = tr("ui_actualizar_c725f8bf") }
                    ) {
                        Text("↻", style = MaterialTheme.typography.headlineSmall)
                    }
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun DriveSection(
    section: Int,
    connection: DriveConnection,
    deviceName: String,
    mobile: Boolean,
    inlineDetail: DriveFile?,
    onDetails: (DriveFile, Boolean) -> Unit
) {
    val upload by connection.upload.collectAsState()
    val account = connection.account
    if (section == 2 || account == null) {
        GlassSurface(modifier = Modifier.fillMaxWidth()) {
            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                DriveAccountControls(connection)
            }
        }
        return
    }
    connection.pendingAccountUpload?.let { request ->
        AlertDialog(onDismissRequest=connection::cancelAccountUpload,
            title={Text(tr("drive5_online_choice"))},
            text={Column(verticalArrangement=Arrangement.spacedBy(8.dp)) {
                Text(request.second.filename,style=MaterialTheme.typography.titleSmall)
                Text(tr("drive5_online_choice_warning"))
            }},
            confirmButton={Button(onClick={connection.confirmAccountUpload(false)}){Text(tr("drive5_without_online"))}},
            dismissButton={Column {
                TextButton(onClick={connection.confirmAccountUpload(true)}){Text(tr("drive5_with_online"),color=MaterialTheme.colorScheme.error)}
                TextButton(onClick=connection::cancelAccountUpload){Text(tr("ui_cancelar_c111e0ab"))}
            }})
    }
    var showNewFolder by remember(account) { mutableStateOf(false) }
    var selected by remember(account, connection.browseKey) { mutableStateOf<String?>(null) }
    var rename by remember(account) { mutableStateOf<DriveFile?>(null) }
    var trash by remember(account) { mutableStateOf<DriveFile?>(null) }
    LaunchedEffect(connection) {
        if (connection.account != null && connection.files == null) connection.refresh()
    }
    upload?.let { DriveUploadCard(it) }
    val reduce = LocalReducedMotion.current
    AnimatedVisibility(connection.trashResult != null,
        enter=if(reduce) androidx.compose.animation.EnterTransition.None else fadeIn()+expandVertically(),
        exit=if(reduce) androidx.compose.animation.ExitTransition.None else fadeOut()+shrinkVertically()) {
        connection.trashResult?.let { result ->
            Surface(color=if(result.second == false) MaterialTheme.colorScheme.errorContainer else MaterialTheme.colorScheme.secondaryContainer,
                shape=RoundedCornerShape(14.dp)) {
                Column(Modifier.fillMaxWidth().padding(16.dp),horizontalAlignment=Alignment.CenterHorizontally,
                    verticalArrangement=Arrangement.spacedBy(8.dp)) {
                    if(result.second==null) CircularProgressIndicator(Modifier.size(28.dp))
                    else Text(if(result.second==true) "✓" else "×",style=MaterialTheme.typography.headlineLarge)
                    Text(tr(if(result.second==true) "ui_movido_a_la_papelera_3745ff22" else if(result.second==false) "drive5_trash_error" else "drive5_trashing"),
                        style=MaterialTheme.typography.titleMedium)
                    Text(result.first)
                    result.third?.let { Text(it,style=MaterialTheme.typography.bodySmall) }
                    if(result.second!=null) TextButton(onClick=connection::closeTrashResult) {Text(tr("ui_cerrar_4b0816bb"))}
                }
            }
        }
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(enabled = !connection.busy && !connection.cachedView, onClick = { connection.upload(deviceName) }) { Text(tr("ui_subir_archivo_5eba5035")) }
                OutlinedButton(enabled = !connection.busy && !connection.cachedView, onClick = { showNewFolder = true }) { Text(tr("ui_nueva_carpeta_bc9dab6e")) }
                if (!mobile) TextButton(enabled = !connection.busy, onClick = connection::refresh) { Text(tr("ui_actualizar_c725f8bf")) }
            }
            if (connection.busy) {
                LinearProgressIndicator(Modifier.fillMaxWidth())
                Text(tr("ui_cargando_o_ejecutando_una_5060cf72"), style = MaterialTheme.typography.bodySmall)
            }
            if (connection.cachedView) Text(tr("ui_mostrando_la_ultima_lista_828a61bc"),
                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            val error = connection.browseError
            if (error != null) {
                Surface(color = MaterialTheme.colorScheme.errorContainer,
                    contentColor = MaterialTheme.colorScheme.onErrorContainer, shape = RoundedCornerShape(12.dp)) {
                    Column(Modifier.fillMaxWidth().padding(12.dp)) {
                        SelectionContainer { Text(error) }
                        if(connection.canRetryIncident) TextButton(onClick = connection::retryIncident) { Text(tr("ui_reintentar_adec7b4f")) }
                    }
                }
            } else if (connection.message.isNotBlank()) SelectionContainer { Text(connection.message) }
            val files = connection.files
            val ordered = remember(files) { orderedDriveFiles(files.orEmpty()) }
            LaunchedEffect(account,connection.browseKey,files,connection.cachedView,connection.busy) {
                if (!connection.cachedView && !connection.busy) ordered.filter { it.isFolder }.forEach { connection.scanSize(it) }
            }
            ordered.forEachIndexed { index, file ->
                if (index == 0 || ordered[index - 1].isFolder != file.isFolder) {
                    Text(if (file.isFolder) tr("ui_carpetas_d3363c39") else tr("ui_archivos_9cc5b00d"),
                        style = MaterialTheme.typography.labelLarge, color = MaterialTheme.colorScheme.primary)
                } else HorizontalDivider()
                val canOpen = file.isFolder || (!connection.cachedView && file.canDownload && file.isBinary)
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    val coverName = if (file.isFolder || file.isSaveFolder) connection.currentDriveGameName ?: file.name else null
                    if (file.kind == "account") CloudMiiPicture(file,32)
                    else if (file.isSaveFolder && coverName != null) SaveCover(coverName)
                    else InteriorGlyph(InteriorIcon.ARCHIVOS, Modifier.size(24.dp), MaterialTheme.colorScheme.primary)
                    Column(
                        Modifier.weight(1f).heightIn(min = 48.dp)
                            .clip(RoundedCornerShape(10.dp))
                            .workspaceClickable(enabled = canOpen && !connection.busy,
                                onClickLabel = if (file.isFolder) tr("ui_abrir_carpeta_71afb608") else tr("ui_abrir_archivo_45c91715")) {
                                if (file.isFolder) connection.openFolder(file)
                                else connection.download(file, open = true)
                            }
                            .padding(vertical = 8.dp),
                        verticalArrangement = Arrangement.Center
                    ) {
                        Text(file.name, style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
                        if (file.isSaveFolder) Text(tr("ui_respaldo_f5fa8480"), style = MaterialTheme.typography.labelSmall)
                        else if (file.isFolder) Text(tr("ui_carpeta_26085753"), style = MaterialTheme.typography.labelSmall)
                        Text(driveFileSizeLabel(file,connection),style=MaterialTheme.typography.labelSmall)
                        if (file.isSaveFolder) file.note?.let { Text(it, style = MaterialTheme.typography.bodySmall) }
                        if (!file.isFolder || file.isSaveFolder) {
                            val date = file.uploadedAt ?: file.driveCreatedAt
                            if (date != null) UploadDetails(date, file.uploadedFrom, connection.timeZone)
                        }
                    }
                    Box {
                        IconButton(
                            enabled = !connection.busy,
                            onClick = { selected = file.id },
                            modifier = Modifier.semantics { contentDescription = tr("ui_opciones_de_be6c0c8f", file.name) }
                        ) { Text("⋯", style = MaterialTheme.typography.titleLarge) }
                        DropdownMenu(expanded = selected == file.id, onDismissRequest = { selected = null }) {
                            DropdownMenuItem(text = { Text(tr("ui_mostrar_informacion_609d1e0a")) }, onClick = {
                                selected = null
                                onDetails(file, false)
                            })
                            if (!connection.cachedView && (file.isSaveFolder || (file.canDownload && file.isBinary))) {
                                DropdownMenuItem(
                                    text = { Text(if (file.isSaveFolder) tr("ui_guardar_en_recibidos_ee89d54f") else tr("ui_descargar_8b98cb1d")) },
                                    onClick = { selected = null; connection.download(file) }
                                )
                            }
                            if (!connection.cachedView && file.canRename) {
                                DropdownMenuItem(text = { Text(tr("ui_cambiar_nombre_3c22db1d")) },
                                    leadingIcon = { InteriorGlyph(InteriorIcon.LAPIZ, Modifier.size(18.dp), MaterialTheme.colorScheme.onSurfaceVariant) }, onClick = { selected = null; rename = file })
                            }
                            if (!connection.cachedView && file.isBinary && file.canModifyContent) {
                                DropdownMenuItem(text = { Text(tr("ui_reemplazar_archivo_2a7a6ad7")) }, onClick = {
                                    selected = null
                                    connection.replace(file, deviceName)
                                })
                            }
                            if (!connection.cachedView && file.canTrash) {
                                DropdownMenuItem(text = { Text(tr("ui_mover_a_la_papelera_08afe08a")) },
                                    leadingIcon = { InteriorGlyph(InteriorIcon.PAPELERA, Modifier.size(18.dp), MaterialTheme.colorScheme.onSurfaceVariant) }, onClick = { selected = null; trash = file })
                            }
                            if (!file.isBinary && !file.isFolder) {
                                DropdownMenuItem(text = { Text(tr("ui_documento_de_google_d24de378")) }, enabled = false, onClick = {})
                            }
                            if (file.isFolder && !file.isSaveFolder && !file.canRename && !file.canTrash) {
                                DropdownMenuItem(text = { Text(tr("ui_abrir_carpeta_71afb608")) }, onClick = { selected = null; connection.openFolder(file) })
                            }
                            if (file.isBinary && !file.canDownload && !file.canRename && !file.canModifyContent && !file.canTrash) {
                                DropdownMenuItem(text = { Text(tr("ui_sin_acciones_disponibles_d2e7e313")) }, enabled = false, onClick = {})
                            }
                        }
                    }
                }
                if (inlineDetail?.id == file.id) GlassSurface(Modifier.fillMaxWidth()) {
                    Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                        DriveFileMetadata(inlineDetail,connection)
                        TextButton(onClick = { onDetails(file, true) }) { Text(tr("ui_ver_detalles_3eb6d473")) }
                    }
                }
            }
        }
    }
    if (showNewFolder) {
        DriveNameDialog(tr("ui_nueva_carpeta_bc9dab6e"), "", { showNewFolder = false }) {
            showNewFolder = false
            connection.newFolder(it, deviceName)
        }
    }
    rename?.let { file ->
        DriveNameDialog(tr("ui_cambiar_nombre_3c22db1d"), file.name, { rename = null }) {
            rename = null
            connection.rename(file, it)
        }
    }
    trash?.let { file ->
        AlertDialog(
            onDismissRequest = { trash = null },
            title = { Text(tr("ui_mover_a_la_papelera_7fe35f03")) },
            text = { Text(tr("ui_se_podra_recuperar_desde_c308df9c", file.name)) },
            confirmButton = {
                TextButton(onClick = { trash = null; connection.trash(file) }) { Text(tr("ui_mover_a_la_papelera_08afe08a")) }
            },
            dismissButton = { TextButton(onClick = { trash = null }) { Text(tr("ui_cancelar_c111e0ab")) } }
        )
    }
}

@Composable
private fun CloudMiiPicture(file:DriveFile,side:Int) {
    val bitmap=remember(file.miiAvatar) {
        file.miiAvatar?.let(::driveMiiPng)?.let { decodeImagePreviewOrNull(it,"miiimg00.png","image/png") }
    }
    if(bitmap!=null) MiiPortrait(bitmap,file.name,
        Modifier.size(side.dp).clip(RoundedCornerShape(8.dp)))
    else Box(Modifier.size(side.dp).clip(RoundedCornerShape(8.dp))
        .background(MaterialTheme.colorScheme.surfaceVariant),contentAlignment=Alignment.Center) {
        Text(initialsOf(file.name),style=MaterialTheme.typography.labelMedium)
    }
}

@Composable
private fun DriveFileMetadata(file: DriveFile, connection: DriveConnection) {
    if(file.kind=="account") Row(verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(10.dp)) {
        CloudMiiPicture(file,64)
        Column {
            Text(file.name,style=MaterialTheme.typography.titleMedium,softWrap=true)
            file.miiAvatar?.let { Text("Mii · ${it.profileId.uppercase()}",style=MaterialTheme.typography.labelSmall) }
        }
    } else Text(file.name, style = MaterialTheme.typography.titleMedium, softWrap = true)
    val size = driveFileSizeLabel(file,connection)
    val fields = listOf(
        tr("ui_tamano_78c6e9b4") to size,
        tr("ui_origen_0285f6d3") to (file.uploadedFrom ?: tr("ui_no_registrado_b1144655")),
        (if (file.uploadedAt != null) tr("ui_subida_cad118b7") else tr("ui_creacion_en_drive_ece22a59")) to
            ((file.uploadedAt ?: file.driveCreatedAt)?.let { formatDriveTimeInZone(it,connection.timeZone) } ?: tr("ui_no_registrada_644f5983")),
        tr("ui_modificacion_en_drive_218579d4") to (file.modifiedAt?.let { formatDriveTimeInZone(it,connection.timeZone) } ?: tr("ui_no_registrada_644f5983")),
        tr("ui_actualizacion_en_creamcloud_db7201ac") to (file.updatedAt?.let { formatDriveTimeInZone(it,connection.timeZone) } ?: tr("ui_no_registrada_644f5983")),
        tr("ui_actualizado_desde_5b264211") to (file.updatedFrom ?: tr("ui_no_registrado_b1144655"))
    )
    fields.forEach { (label, value) ->
        Text(label, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(value, style = MaterialTheme.typography.bodyMedium, softWrap = true)
    }
}

@Composable
private fun DriveFileDialog(connection: DriveConnection, file: DriveFile, close: () -> Unit) {
    LaunchedEffect(file.id,connection.cachedView,connection.busy) { connection.scanSize(file) }
    val slots by produceState<Result<List<DriveFile>>?>(null, file.id, connection.cachedView) {
        if (file.isFolder && !file.isSaveFolder && !connection.cachedView) {
            value = try {
                Result.success(connection.inspectFolder(file).filter { it.isSaveFolder ||
                    (it.isBinary && it.name.endsWith(".zip", ignoreCase = true)) })
            } catch (exception: CancellationException) {
                throw exception
            } catch (exception: Exception) {
                Result.failure(exception)
            }
        }
    }
    var selectedSlot by remember(file.id) { mutableStateOf<String?>(null) }
    AlertDialog(onDismissRequest = close, title = { Text(tr("ui_detalles_de_nube_b83f9cf4")) }, text = {
        Column(Modifier.fillMaxWidth().heightIn(max = 500.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(5.dp)) {
            SelectionContainer {
                Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                    DriveFileMetadata(file,connection)
                    Text(tr("ui_tipo_6cc6198d"), style = MaterialTheme.typography.labelSmall)
                    Text(if (file.isSaveFolder) tr("ui_slot_de_partida_0ee24d67") else if (file.isFolder) tr("ui_carpeta_26085753") else file.mimeType)
                    file.note?.let { Text(it) }
                }
            }
            if (file.isFolder && !file.isSaveFolder && !connection.cachedView) {
                val result = slots
                when {
                    result == null -> LinearProgressIndicator(Modifier.fillMaxWidth())
                    result.isFailure -> Text(tr("ui_no_se_pudieron_consultar_fe5f6911"))
                    result.getOrThrow().isNotEmpty() -> {
                        HorizontalDivider()
                        Text(tr("ui_slots_de_la_carpeta_7c8967c5"), style = MaterialTheme.typography.titleSmall)
                        result.getOrThrow().forEach { slot ->
                            TextButton(onClick = { selectedSlot = if (selectedSlot == slot.id) null else slot.id }) {
                                Text(slot.name, softWrap = true)
                            }
                            if (selectedSlot == slot.id) {
                                val resolvedSlot by produceState(slot, slot, connection.cachedView) {
                                    value = slot
                                    if (!connection.cachedView) value = try {
                                        connection.inspectMetadata(slot)
                                    } catch (cancelled: CancellationException) {
                                        throw cancelled
                                    } catch (_: Exception) { slot }
                                }
                                DriveFileMetadata(resolvedSlot,connection)
                                TextButton(enabled = !connection.busy && (resolvedSlot.isSaveFolder || resolvedSlot.canDownload),
                                    onClick = { close(); connection.download(resolvedSlot) }) { Text(tr("ui_descargar_slot_327d68b4")) }
                            }
                        }
                    }
                }
            }
            if (file.isFolder && !file.isSaveFolder) TextButton(enabled = !connection.busy, onClick = {
                close()
                connection.openFolder(file)
            }) { Text(tr("ui_ver_contenido_1429ee9e")) }
            if (!connection.cachedView && (file.isSaveFolder || (file.isBinary && file.canDownload)))
                TextButton(enabled = !connection.busy, onClick = { close(); connection.download(file) }) { Text(tr("ui_descargar_8b98cb1d")) }
        }
    }, confirmButton = { TextButton(onClick = close) { Text(tr("ui_cerrar_4b0816bb")) } })
}

@Composable
private fun DriveUploadCard(upload: DriveUpload) {
    val progress by animateFloatAsState(
        targetValue = upload.progress,
        animationSpec = tween(260),
        label = "drive-upload-progress"
    )
    val status = when (upload.status) {
        DriveUploadStatus.UPLOADING -> if (upload.progress >= 1f) tr("ui_confirmando_con_google_drive_244332db") else tr("ui_subiendo_archivo_69aff211")
        DriveUploadStatus.COMPLETE -> tr("ui_subida_completada_0883bf4e")
        DriveUploadStatus.FAILED -> tr("ui_no_se_pudo_subir_ec1a711d")
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(status, style = MaterialTheme.typography.labelLarge)
            Text(upload.name, style = MaterialTheme.typography.titleLarge)
            UploadDetails(upload.timestamp, upload.device)
            if (upload.status != DriveUploadStatus.FAILED) {
                if (upload.status == DriveUploadStatus.UPLOADING && upload.progress >= 1f) {
                    LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                } else {
                    LinearProgressIndicator(progress = { progress }, modifier = Modifier.fillMaxWidth())
                }
                val percent = if (upload.status == DriveUploadStatus.COMPLETE) 100 else (progress * 100).toInt()
                Text("$percent %", style = MaterialTheme.typography.labelMedium)
            }
        }
    }
}

@Composable
private fun UploadDetails(timestamp: String, device: String?, zone: String? = null) {
    val date = remember(timestamp,zone) { formatDriveTimeInZone(timestamp,zone) }
    Text(
        listOfNotNull(date, device?.let { tr("ui_desde_29936d1b", it) }).joinToString(" · "),
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )
}

@Composable
private fun DriveNameDialog(title: String, initial: String, onDismiss: () -> Unit, onSave: (String) -> Unit) {
    var name by remember { mutableStateOf(initial) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(title) },
        text = {
            OutlinedTextField(
                value = name,
                onValueChange = { name = it },
                label = { Text(tr("ui_nombre_e68491e9")) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
        },
        confirmButton = { TextButton(enabled = name.isNotBlank(), onClick = { onSave(name.trim()) }) { Text(tr("ui_guardar_a0b626d6")) } },
        dismissButton = { TextButton(onClick = onDismiss) { Text(tr("ui_cancelar_c111e0ab")) } }
    )
}


@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun ReceivedBackupCard(
    backup: ReceivedBackup,
    onOpen: () -> Unit,
    onHide: () -> Unit,
    onDelete: () -> Unit
) {
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            BackupGameHeading(backup.games.firstOrNull(), backup.name)
            Text(
                "${displayBackupSource(backup.source)} · ${com.cremacloud.testtransfer.displayBackupTransport(backup.transport)} · ${GoogleDrive.formatUploadTime(backup.receivedAt)}",
                style = MaterialTheme.typography.bodySmall
            )
            backup.issue?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            TransferRecordActions(onPrimary = onOpen, onHide = onHide, onDelete = onDelete)
        }
    }
}

/** Iniciales para el marcador de posición cuando no hay foto de la cuenta. */
private fun initialsOf(name: String): String {
    val words = name.trim().split(' ', '_', '-').filter { it.isNotBlank() }
    return when {
        words.isEmpty() -> "?"
        words.size == 1 -> words.first().take(2).uppercase()
        else -> (words.first().take(1) + words[1].take(1)).uppercase()
    }
}

/**
 * Tarjeta de cuenta con el mismo lenguaje visual que un archivo recibido:
 * miniatura cuadrada + nombre de la cuenta + metadatos + acciones.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun ReceivedAccountCard(
    backup: ReceivedBackup,
    account: AccountBackupSummary?,
    onOpenEmulator: () -> Unit,
    onHide: () -> Unit,
    onDelete: () -> Unit
) {
    val avatar = remember(account?.backupId, account?.avatar) {
        account?.avatar?.let { bytes ->
            decodeImagePreviewOrNull(bytes, "miiimg00.png", "image/png")
        }
    }
    val name = account?.accountName?.takeIf { it.isNotBlank() } ?: backup.name.removeSuffix(".zip")
    val profiles = account?.profiles.orEmpty()

    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(7.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(
                modifier = Modifier
                    .size(56.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(MaterialTheme.colorScheme.surfaceVariant),
                contentAlignment = Alignment.Center
            ) {
                if (avatar != null) {
                    MiiPortrait(avatar,name,Modifier.fillMaxSize())
                } else {
                    Text(
                        text = initialsOf(name),
                        style = MaterialTheme.typography.titleMedium,
                        fontWeight = FontWeight.SemiBold,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
            }
            Column(
                modifier = Modifier.weight(1f),
                verticalArrangement = Arrangement.spacedBy(3.dp)
            ) {
                Text(
                    text = name,
                    style = MaterialTheme.typography.labelLarge,
                    fontWeight = FontWeight.Bold,
                    color = MaterialTheme.colorScheme.onSurface
                )
                Text(
                    text = tr("ui_cuenta_de_wii_u_6dde1384"),
                    style = MaterialTheme.typography.bodySmall,
                    fontWeight = FontWeight.SemiBold,
                    color = MaterialTheme.colorScheme.primary
                )
                if (profiles.isNotEmpty()) {
                    Text(
                        text = tr("ui_perfiles_d88d1a78", profiles.joinToString(", ") { it.name }),
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Text(
                    text = buildString {
                        if (account != null) {
                            append(tr("ui_red_a724b099"))
                            append(account.network.label)
                            append(" · ")
                        }
                        append(displayBackupSource(backup.source))
                        append(" · ")
                        append(GoogleDrive.formatUploadTime(backup.receivedAt))
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
                backup.issue?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        }
        TransferRecordActions(primaryLabel=tr("account_direct_title"),onPrimary = onOpenEmulator, onHide = onHide, onDelete = onDelete)
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun BackupDetails(
    connection: DriveConnection, backup: ReceivedBackup, deviceName: String,
    send: (suspend (PickedTestFile) -> Unit)?, onClose: () -> Unit
) {
    val shown = connection.received.firstOrNull { it.id == backup.id } ?: backup
    var game by remember(backup.id) { mutableStateOf(backup.games.firstOrNull()) }
    val profileChoices=game?.profiles.orEmpty().map { it.id to it.name }
    val (favorite,toggleFavorite)=rememberFavoriteProfile("received:${backup.source}",profileChoices)
    var selected by remember(game) { mutableStateOf<Set<String>>(emptySet()) }
    var touched by remember(game) { mutableStateOf(false) }
    LaunchedEffect(game,favorite) {
        if(!touched && selected.isEmpty() && favorite != null) selected=setOf(favorite)
    }
    var restore by remember(backup.id) { mutableStateOf(false) }
    if (restore) {
        game?.let { CemuRestoreDialog(backup, it) { restore = false } }
        return
    }
    var wholeExport by remember(backup.id) { mutableStateOf(false) }
    if(wholeExport) AlertDialog(onDismissRequest={wholeExport=false},
        title={Text(tr("drive5_whole_export"))},text={Text(tr("drive5_whole_export_confirm",backup.games.size))},
        confirmButton={TextButton(onClick={wholeExport=false;connection.exportBackup(backup,null,emptySet());onClose()}) {
            Text(tr("drive5_whole_export"))
        }},dismissButton={TextButton(onClick={wholeExport=false}) {Text(tr("ui_cancelar_c111e0ab"))}})
    var slot by remember(backup.id) { mutableStateOf(false) }
    var name by remember(backup.id) { mutableStateOf("") }
    var note by remember(backup.id) { mutableStateOf(backup.note.orEmpty()) }
    var update by remember(backup.id) { mutableStateOf(false) }
    var replaceAll by remember(backup.id) { mutableStateOf(false) }
    AlertDialog(
        onDismissRequest = onClose,
        title = { BackupGameHeading(game, backup.name) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("${displayBackupSource(backup.source)} · ${com.cremacloud.testtransfer.displayBackupTransport(backup.transport)}")
                Text(tr("ui_recibido_a66d6604", GoogleDrive.formatUploadTime(backup.receivedAt)))
                backup.originalAt?.let { Text(tr("ui_fecha_en_drive_f146c995", GoogleDrive.formatUploadTime(it))) }
                backup.issue?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                shown.note?.takeIf { it.isNotBlank() }?.let { Text(tr("ui_nota_de_drive_349f8a99", it)) }
                if (backup.games.size > 1) FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    backup.games.forEach { option ->
                        OutlinedButton(onClick = { game = option }) { Text(option.name) }
                    }
                }
                game?.let { current ->
                    Text(tr("ui_juego_3aa9ffed", current.id))
                    Text(tr("drive5_select_profiles"),style=MaterialTheme.typography.titleSmall)
                    current.profiles.forEach { profile ->
                        Row(verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(8.dp)) {
                            OutlinedButton(onClick = {
                                touched=true
                                selected = if (profile.id in selected) selected - profile.id else selected + profile.id
                            },modifier=Modifier.weight(1f)) { Text((if (profile.id in selected) "✓ " else "") + profile.displayName) }
                            if(profile.id!="common") TextButton(onClick={toggleFavorite(profile.id)}) {
                                Text(if(favorite==profile.id) "★" else "☆",Modifier.semantics {
                                    contentDescription=tr(if(favorite==profile.id) "drive5_unfavorite" else "drive5_favorite")
                                })
                            }
                        }
                    }
                    TextButton(onClick={touched=true;selected=current.profiles.filter { it.id!="common" }.map { it.id }.toSet()}) {
                        Text(tr("drive5_all_profiles"))
                    }
                }
                if (slot) {
                    OutlinedTextField(value = name, onValueChange = { name = it }, label = { Text(tr("ui_nombre_del_slot_f8e8e7aa")) },
                        placeholder = { Text(tr("ui_vacio_para_asignar_slot_63148bb8")) }, singleLine = true)
                    OutlinedTextField(note, { if (it.length <= MAX_DRIVE_SLOT_NOTE) note = it },
                        label = { Text(tr("ui_nota_del_slot_4509406f")) }, minLines = 2, maxLines = 4)
                    OutlinedButton(onClick = { update = !update; replaceAll = false }) {
                        Text(if (update) tr("ui_actualizar_slot_existente_f6a454aa") else tr("ui_crear_slot_e4b59f03"))
                    }
                    if (update) OutlinedButton(onClick = { replaceAll = !replaceAll }) {
                        Text(if (replaceAll) tr("ui_reemplazar_slot_completo_5cae0b41") else tr("ui_conservar_los_demas_perfiles_770428d7"))
                    }
                }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(enabled = game?.profiles?.isNotEmpty() == true && !connection.busy, onClick = { restore = true }) {
                        Text(tr("ui_restaurar_en_el_emulador_ea679d46"))
                    }
                    OutlinedButton(enabled = !connection.busy, onClick = {
                        wholeExport=true
                    }) { Text(tr("drive5_whole_export")) }
                    OutlinedButton(enabled = selected.isNotEmpty() && !connection.busy, onClick = {
                        connection.exportBackup(backup, game, selected)
                        onClose()
                    }) { Text(tr("ui_exportar_seleccion_f624b51f")) }
                    if (canShareReceivedBackup) OutlinedButton(enabled = !connection.busy && (game==null || selected.isNotEmpty()), onClick = {
                        connection.exportBackup(backup, game, selected, share = true)
                        onClose()
                    }) { Text(tr("ui_compartir_zip_579fc030")) }
                    if (send != null) OutlinedButton(enabled = !connection.busy && backup.issue == null && (game==null || selected.isNotEmpty()), onClick = {
                        connection.sendBackup(backup, game, selected, send)
                        onClose()
                    }) { Text(tr("ui_enviar_por_red_local_7d30118a")) }
                    if (!slot && connection.account != null) {
                        Button(enabled = selected.isNotEmpty() && !connection.busy, onClick = { slot = true }) { Text(tr("ui_guardar_en_slot_496645a4")) }
                    }
                }
            }
        },
        confirmButton = {
            if (slot) Button(enabled = selected.isNotEmpty() && (!update || name.isNotBlank()) && !connection.busy, onClick = {
                game?.let { connection.uploadSlot(backup, it, selected, name, note, update, replaceAll, deviceName) }
                onClose()
            }) { Text(if (replaceAll) tr("ui_confirmar_reemplazo_6ee84b5e") else if (update) tr("ui_actualizar_slot_7aedb21b") else tr("ui_crear_slot_e4b59f03")) }
        },
        dismissButton = { TextButton(onClick = onClose) { Text(tr("ui_cerrar_4b0816bb")) } }
    )
}


@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun DriveIncidentDetails(connection: DriveConnection) {
    val incident = connection.incident
    if (connection.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
    if (incident != null) {
        Text(GoogleDrive.formatUploadTime(incident.time))
        SelectionContainer { Text(incident.reason, color = MaterialTheme.colorScheme.error) }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if(connection.canRetryIncident) Button(enabled = !connection.busy, onClick = connection::retryIncident) { Text(tr("ui_reintentar_adec7b4f")) }
            OutlinedButton(enabled = !connection.busy, onClick = connection::dismissIncident) { Text(tr("ui_descartar_63a77c77")) }
            TextButton(enabled = !connection.busy, onClick = connection::saveIncidentLog) { Text(tr("ui_guardar_log_4c29a680")) }
        }
    }
    if (connection.message.isNotBlank() && connection.message != incident?.reason) Text(connection.message)
}

@Composable
internal fun DesktopFilesEmpty(title: String, subtitle: String) {
    val palette = MaterialTheme.colorScheme
    Column(
        Modifier.padding(16.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Surface(shape = RoundedCornerShape(18.dp), color = palette.surfaceVariant) {
            Box(Modifier.size(62.dp), contentAlignment = Alignment.Center) {
                com.cremacloud.ThemeIcon(com.cremacloud.ThemeIconKind.DRIVE, Modifier.size(28.dp), palette.primary)
            }
        }
        Text(title, style = MaterialTheme.typography.titleMedium, textAlign = androidx.compose.ui.text.style.TextAlign.Center)
        Text(subtitle, style = MaterialTheme.typography.bodySmall, color = palette.onSurfaceVariant,
            textAlign = androidx.compose.ui.text.style.TextAlign.Center)
    }
}

internal fun displayBackupSource(source: String): String = when (source) {
    "Este dispositivo" -> tr("ui_este_dispositivo_2ec91ac1")
    "Cuenta de Google Drive" -> tr("ui_cuenta_de_google_drive_a061b763")
    else -> source
}
