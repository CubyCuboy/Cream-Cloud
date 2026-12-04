package com.cremacloud.ui

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.produceState
import androidx.compose.ui.Alignment
import androidx.compose.ui.graphics.ImageBitmap
import com.cremacloud.core.GameSeedCatalog
import com.cremacloud.core.GameSystem
import com.cremacloud.core.loadGameIcon
import com.cremacloud.core.matchSaveCover
import com.cremacloud.core.offlineCoverTitles
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.BackupGame
import com.cremacloud.core.LAN_SAVE_TREE_MIME
import com.cremacloud.core.ReceivedBackup
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.canShareReceivedBackup
import com.cremacloud.core.shareReceivedBackup
import com.cremacloud.core.DriveAuthorization
import com.cremacloud.core.DriveFile
import com.cremacloud.core.GoogleDrive
import com.cremacloud.core.MAX_DRIVE_FILE_BYTES
import com.cremacloud.core.rememberDriveAuthorization
import com.cremacloud.core.currentIsoTimestamp
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.testtransfer.openSavedFile
import com.cremacloud.testtransfer.pickLocalTestFile
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.launch
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

@Composable
private fun BackupGameHeading(game: BackupGame?, fallback: String) {
    val smart by smartCoverDownloadPreference.collectAsState(initial = false)
    val image by produceState<ImageBitmap?>(null, game, smart) {
        value = null
        if (game != null) value = withContext(Dispatchers.IO) {
            val name = game.name.removeSuffix(" · USB").removeSuffix(" · Consola")
            val catalog = GameSeedCatalog.titlesFor(GameSystem.WIIU) + offlineCoverTitles(GameSystem.WIIU)
            matchSaveCover(name + ".zip", catalog)?.let { loadGameIcon(it, smart) }
        }
    }
    Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
        image?.let { Image(it, contentDescription = null, modifier = Modifier.size(56.dp)) }
        Text(game?.name ?: fallback, style = MaterialTheme.typography.titleMedium)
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
    val status: DriveUploadStatus = DriveUploadStatus.UPLOADING
)

internal data class DriveIncident(val time: String, val reason: String)

internal class DriveConnection(
    private val authorization: DriveAuthorization,
    private val scope: CoroutineScope
) {
    var incident by mutableStateOf<DriveIncident?>(null)
        private set
    private var retryAction: (suspend () -> Unit)? = null

    fun retryIncident() {
        val action = retryAction ?: return
        perform(action)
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
                message = "Registro guardado en $path"
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                message = "No se pudo guardar el log."
            }
        }
    }

    var account by mutableStateOf(authorization.savedAccount())
        private set
    var busy by mutableStateOf(false)
        private set
    var message by mutableStateOf("")
        private set
    var downloadingFilename by mutableStateOf<String?>(null)
        private set
    private val _upload = MutableStateFlow<DriveUpload?>(null)
    val upload = _upload.asStateFlow()

    var files by mutableStateOf<List<DriveFile>?>(null)
        private set
    private var folderPath by mutableStateOf<List<DriveFile>>(emptyList())

    var received by mutableStateOf<List<ReceivedBackup>>(emptyList())
        private set

    suspend fun ingestTransfers(records: List<TransferredFileRecord>) {
        var changed = false
        for (record in records) {
            try {
                changed = ReceivedBackups.ingestLan(record) || changed
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (_: Exception) {
                // El historial general conserva los archivos que no son respaldos válidos.
            }
        }
        if (changed) received = ReceivedBackups.list()
    }

    fun sendBackup(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>,
                   send: suspend (PickedTestFile) -> Unit) = perform {
        val bytes = ReceivedBackups.tree(backup.id, game, profiles)
        send(PickedTestFile(backup.name.replace(Regex("(?i)\\.zip$"), ""), LAN_SAVE_TREE_MIME, bytes))
        message = "Respaldo enviado y verificado."
    }

    fun loadReceived() = perform { received = ReceivedBackups.list() }

    fun importBackup() = perform {
        val file = pickLocalTestFile() ?: return@perform
        check(file.filename.endsWith(".zip", true)) { "Selecciona un respaldo ZIP." }
        ReceivedBackups.add(file.filename, file.bytes, "Este dispositivo", "Importado", null)
        received = ReceivedBackups.list()
        message = "Respaldo disponible en Recibidos."
    }

    fun deleteBackup(backup: ReceivedBackup) = perform {
        ReceivedBackups.remove(backup.id)
        received = ReceivedBackups.list()
        message = "Copia local quitada."
    }

    fun exportBackup(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>, share: Boolean = false) = perform {
        if (!share) {
            val folder = ReceivedBackups.exportFolder(backup, game, profiles)
            message = "Carpeta exportada en $folder"
            return@perform
        }
        val original = ReceivedBackups.bytes(backup.id)
        val bytes = if (game == null) original else ReceivedBackups.select(original, game, profiles)
        val path = GoogleDrive.saveFile(backup.name.replace(Regex("(?i)\\.zip$"), "") + ".zip", "application/zip", bytes)
        message = if (share && shareReceivedBackup(path)) "Respaldo listo para compartir." else "Respaldo exportado en $path"
    }

    fun uploadSlot(
        backup: ReceivedBackup, game: BackupGame, profiles: Set<String>, name: String?,
        updateExisting: Boolean, replaceAll: Boolean, device: String
    ) = perform {
        val linked = account ?: return@perform
        val token = authorization.accessToken(linked)
        val marker = " [${game.id}]"
        val saves = ensureDriveFolder(token, linked.folderId, "Saves")
        val existing = (GoogleDrive.list(token, saves.id) + GoogleDrive.list(token, linked.folderId))
            .filter { it.isFolder && (it.name.equals(game.name, true) || it.name.endsWith(marker, true)) }
        val folder = existing.firstOrNull() ?: ensureDriveFolder(token, saves.id, game.name.take(100))
        val slots = GoogleDrive.list(token, folder.id)
        val assigned = name?.trim()?.replace(Regex("(?i)\\.zip$"), "")?.trim()?.takeIf { it.isNotEmpty() }
            ?: generateSequence(1) { it + 1 }.map { "Slot $it" }
                .first { candidate -> slots.none { it.name.removeSuffix(".zip").equals(candidate, true) } }
        check(assigned.length <= 100 && assigned.none { it in "/\\\\:" || it.isISOControl() }) { "El nombre del slot no es válido." }
        val matches = slots.filter { it.name.trim().replace(Regex("(?i)\\.zip$"), "").trim().equals(assigned, true) }
        check(matches.size <= 1) { "Drive tiene slots duplicados con ese nombre." }
        val previous = matches.singleOrNull()
        check(!updateExisting || previous != null) { "No se encontró ese slot para actualizar." }
        check(updateExisting || previous == null) { "Ya existe un slot con ese nombre para este juego." }
        val addition = ReceivedBackups.tree(backup.id, game, profiles)
        val payload = if (previous == null || replaceAll) addition else ReceivedBackups.merge(
            if (previous.isSaveFolder) GoogleDrive.fetchSaveFolder(token, previous.id) else GoogleDrive.download(token, previous.id),
            addition, game.copy(profiles = game.profiles.filter { it.id in profiles })
        )
        val created = GoogleDrive.placeSaveFolder(token, folder.id, assigned, game.id, device, currentIsoTimestamp(), payload)
        if (previous != null) {
            try { GoogleDrive.trash(token, previous.id) }
            catch (failure: Exception) {
                kotlinx.coroutines.withContext(kotlinx.coroutines.NonCancellable) { runCatching { GoogleDrive.trash(token, created) } }
                throw failure
            }
        }
        message = "$assigned guardado en Drive."
        files = GoogleDrive.list(token, currentFolder(linked.folderId))
    }

    private suspend fun ensureDriveFolder(token: String, parent: String, name: String): DriveFile {
        fun find(files: List<DriveFile>) = files.firstOrNull { it.isFolder && it.name.equals(name, true) }
        find(GoogleDrive.list(token,parent))?.let { return it }
        GoogleDrive.createFolder(token,parent,name)
        return find(GoogleDrive.list(token,parent)) ?: error("No se pudo abrir la carpeta $name.")
    }

    val folderLabel: String get() = (listOf("CreamCloud") + folderPath.map { it.name }).joinToString(" / ")
    val insideSubfolder: Boolean get() = folderPath.isNotEmpty()


    fun link() = perform {
        val token = authorization.signIn() ?: return@perform
        val linked = GoogleDrive.prepareAccount(token)
        authorization.rememberAccount(linked)
        account = linked
        message = "Cuenta vinculada. Tu carpeta CreamCloud está lista."
        folderPath = emptyList()
        files = GoogleDrive.list(token, linked.folderId)
    }

    fun unlink() = perform {
        if (account == null) return@perform
        try {
            authorization.signOut()
            message = "Cuenta desvinculada."
        } finally {
            account = authorization.savedAccount()
            files = null
            _upload.value = null
            folderPath = emptyList()
        }
    }

    fun refresh() = perform {
        val linked = account ?: return@perform
        files = GoogleDrive.list(authorization.accessToken(linked), currentFolder(linked.folderId))
    }

    fun openFolder(folder: DriveFile) = navigate(folderPath + folder)

    fun goUp() = navigate(folderPath.dropLast(1))

    private fun navigate(path: List<DriveFile>) = perform {
        val linked = account ?: return@perform
        val next = GoogleDrive.list(authorization.accessToken(linked), path.lastOrNull()?.id ?: linked.folderId)
        folderPath = path
        files = next
    }

    fun upload(deviceName: String) = perform {
        val linked = account ?: return@perform
        val file = pickLocalTestFile() ?: return@perform
        validateSize(file.bytes)
        val folder = currentFolder(linked.folderId)
        val start = DriveUpload(file.filename, currentIsoTimestamp(), deviceName)
        _upload.value = start
        val token = try {
            authorization.accessToken(linked).also { access ->
                val games = if (file.filename.endsWith(".zip", true))
                    runCatching { ReceivedBackups.inspect(file.bytes) }.getOrDefault(emptyList()) else emptyList()
                if (games.isNotEmpty()) {
                    val saves = ensureDriveFolder(access, linked.folderId, "Saves")
                    val group = ensureDriveFolder(access, saves.id, games.singleOrNull()?.name?.take(100) ?: "Respaldo múltiple")
                    val existing = GoogleDrive.list(access, group.id)
                    val name = generateSequence(1) { it + 1 }.map { "Slot $it" }
                        .first { candidate -> existing.none { it.name.removeSuffix(".zip").equals(candidate, true) } }
                    GoogleDrive.placeSaveFolder(access, group.id, name, games.first().id, deviceName, start.timestamp, file.bytes)
                } else {
                    val media = ensureDriveFolder(access, linked.folderId, "Multimedia")
                    GoogleDrive.upload(access, media.id, file.filename, file.mimeType, file.bytes, start.device, start.timestamp) { fraction ->
                        _upload.update { it?.copy(progress = fraction.coerceIn(it.progress, 1f)) }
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
        _upload.update { it?.copy(progress = 1f, status = DriveUploadStatus.COMPLETE) }
        files = GoogleDrive.list(token, folder)
    }

    fun newFolder(name: String) = mutate("Carpeta creada.") { token, folder ->
        GoogleDrive.createFolder(token, folder, name)
    }

    fun rename(file: DriveFile, name: String) = mutate("Nombre actualizado.") { token, folder ->
        val renamed = if (folderPath.lastOrNull()?.name?.matches(Regex(".* \\[([0-9a-fA-F]{16})\\]")) == true &&
            file.name.endsWith(".zip", true)) {
            val stem = name.trim().replace(Regex("(?i)\\.zip$"), "").trim()
            check(stem.isNotEmpty() && stem.length <= 100 && stem.none { it in "/\\\\:" || it.isISOControl() }) {
                "El nombre del slot no es válido."
            }
            "$stem.zip"
        } else name.trim()
        check(GoogleDrive.list(token, folder).none { it.id != file.id && it.name.trim().equals(renamed, true) }) {
            "Ya existe ese nombre en esta carpeta."
        }
        GoogleDrive.rename(token, file.id, renamed)
    }

    fun trash(file: DriveFile) = mutate("Movido a la papelera de Google Drive.") { token, _ ->
        GoogleDrive.trash(token, file.id)
    }

    fun replace(file: DriveFile) = perform {
        val linked = account ?: return@perform
        val replacement = pickLocalTestFile() ?: return@perform
        validateSize(replacement.bytes)
        val token = authorization.accessToken(linked)
        GoogleDrive.replace(token, file.id, replacement.mimeType, replacement.bytes)
        message = "Contenido reemplazado."
        files = GoogleDrive.list(token, currentFolder(linked.folderId))
    }

    fun download(file: DriveFile, open: Boolean = false) = perform {
        val linked = account ?: return@perform
        downloadingFilename = file.name
        try {
            val token = authorization.accessToken(linked)
            if (file.isSaveFolder) {
                val tree = GoogleDrive.fetchSaveFolder(token, file.id)
                ReceivedBackups.addTree(file.name, tree, file.uploadedFrom ?: "Cuenta de Google Drive", "Google Drive", file.uploadedAt)
                received = ReceivedBackups.list()
                message = "Respaldo disponible en Recibidos."
                return@perform
            }
            val bytes = GoogleDrive.download(token, file.id)
            if (file.name.endsWith(".zip", true)) {
                ReceivedBackups.add(file.name, bytes, file.uploadedFrom ?: "Cuenta de Google Drive", "Google Drive", file.uploadedAt)
                received = ReceivedBackups.list()
                message = "Respaldo disponible en Recibidos."
            } else {
                val path = GoogleDrive.saveFile(file.name, file.mimeType, bytes)
                message = if (open && openSavedFile(path)) "Archivo abierto." else "Archivo guardado en $path"
            }
        } finally {
            downloadingFilename = null
        }
    }

    private fun currentFolder(root: String) = folderPath.lastOrNull()?.id ?: root

    private fun validateSize(bytes: ByteArray) {
        check(bytes.size <= MAX_DRIVE_FILE_BYTES) { "El archivo supera los 32 MiB." }
    }

    private fun mutate(success: String, action: suspend (String, String) -> Unit) = perform {
        val linked = account ?: return@perform
        val folder = currentFolder(linked.folderId)
        val token = authorization.accessToken(linked)
        action(token, folder)
        message = success
        files = GoogleDrive.list(token, folder)
    }

    private fun perform(block: suspend () -> Unit) {
        if (busy) return
        busy = true
        message = ""
        scope.launch {
            try {
                block()
            } catch (cancelled: CancellationException) {
                throw cancelled
                if (retryAction === block) {
                    retryAction = null
                    incident = null
                }
            } catch (failure: Exception) {
                message = if (failure is IllegalStateException) failure.message ?: "No se pudo completar la operación."
                    else "No se pudo completar la operación. Revisa la conexión y el almacenamiento."
                retryAction = block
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
    if (account == null) {
        Text(
            "Vincula tu cuenta para guardar respaldos en la carpeta CreamCloud de Google Drive.",
            style = MaterialTheme.typography.bodyMedium
        )
        Button(onClick = connection::link, enabled = !connection.busy) { Text("Vincular Google Drive") }
    } else {
        Text(account.email, style = MaterialTheme.typography.titleMedium)
        Text("Carpeta de respaldos · CreamCloud", style = MaterialTheme.typography.bodyMedium)
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if (onOpenBackups != null) {
                Button(onClick = onOpenBackups) { Text("Ver archivos") }
            }
            OutlinedButton(
                onClick = { confirmUnlink = true },
                enabled = !connection.busy
            ) { Text("Desvincular cuenta") }
        }
    }
    if (connection.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
    if (connection.message.isNotEmpty()) SelectionContainer { Text(connection.message) }
    if (confirmUnlink && account != null) {
        AlertDialog(
            onDismissRequest = { confirmUnlink = false },
            title = { Text("¿Desvincular Google Drive?") },
            text = { Text("La cuenta se desvinculará de este dispositivo. Tus respaldos seguirán en la carpeta CreamCloud de Google Drive.") },
            confirmButton = {
                TextButton(onClick = {
                    confirmUnlink = false
                    connection.unlink()
                }) { Text("Desvincular") }
            },
            dismissButton = { TextButton(onClick = { confirmUnlink = false }) { Text("Cancelar") } }
        )
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun DrivePanel(
    connection: DriveConnection, deviceName: String, send: (suspend (PickedTestFile) -> Unit)? = null
) {
    val upload by connection.upload.collectAsState()
    val account = connection.account
    var showInbox by remember { mutableStateOf(false) }
    var showIncidents by remember { mutableStateOf(false) }
    if (showIncidents) {
        DriveIncidents(connection) { showIncidents = false }
        return
    }
    if (showInbox) {
        BackupsInbox(connection, deviceName, send) { showInbox = false }
        return
    }
    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        OutlinedButton(onClick = { showInbox = true }) { Text("Recibidos") }
        OutlinedButton(onClick = { showIncidents = true }) { Text("Incidencias") }
    }
    var showNewFolder by remember(account) { mutableStateOf(false) }
    var selected by remember(account) { mutableStateOf<DriveFile?>(null) }
    var rename by remember(account) { mutableStateOf<DriveFile?>(null) }
    var trash by remember(account) { mutableStateOf<DriveFile?>(null) }
    LaunchedEffect(connection) {
        if (connection.account != null && connection.files == null) connection.refresh()
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            DriveAccountControls(connection)
        }
    }
    if (account == null) return
    upload?.let { DriveUploadCard(it) }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(connection.folderLabel, style = MaterialTheme.typography.titleLarge)
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                if (connection.insideSubfolder) {
                    OutlinedButton(enabled = !connection.busy, onClick = connection::goUp) { Text("Subir un nivel") }
                }
                Button(enabled = !connection.busy, onClick = { connection.upload(deviceName) }) { Text("Subir archivo") }
                OutlinedButton(enabled = !connection.busy, onClick = { showNewFolder = true }) { Text("Nueva carpeta") }
                TextButton(enabled = !connection.busy, onClick = connection::refresh) { Text("Actualizar") }
            }
            if (connection.files?.isEmpty() == true) Text("Esta carpeta no contiene archivos accesibles para Cream Cloud.")
            connection.files.orEmpty().forEach { file ->
                HorizontalDivider()
                Text(file.name, style = MaterialTheme.typography.titleMedium)
                if ((!file.isFolder || file.isSaveFolder) && file.uploadedAt != null) {
                    UploadDetails(file.uploadedAt, file.uploadedFrom)
                }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    if (file.isFolder) {
                        if (file.isSaveFolder) Button(enabled = !connection.busy, onClick = { connection.download(file) }) {
                            Text("Guardar en Recibidos")
                        }
                        OutlinedButton(enabled = !connection.busy, onClick = { connection.openFolder(file) }) {
                            Text("Abrir carpeta")
                        }
                    } else if (file.canDownload && file.isBinary) {
                        OutlinedButton(enabled = !connection.busy, onClick = { connection.download(file, open = true) }) {
                            Text(if (file.name.endsWith(".zip", true)) "Descargar a Recibidos" else "Abrir archivo")
                        }
                    }
                    TextButton(enabled = !connection.busy, onClick = { selected = file }) { Text("Opciones") }
                }
            }
        }
    }
    if (showNewFolder) {
        DriveNameDialog("Nueva carpeta", "", { showNewFolder = false }) {
            showNewFolder = false
            connection.newFolder(it)
        }
    }
    selected?.let { file ->
        AlertDialog(
            onDismissRequest = { selected = null },
            title = { Text(file.name) },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    if (file.canDownload && file.isBinary) {
                        OutlinedButton(onClick = { selected = null; connection.download(file) }) { Text("Descargar") }
                    }
                    if (file.canRename) {
                        OutlinedButton(onClick = { selected = null; rename = file }) { Text("Cambiar nombre") }
                    }
                    if (file.isBinary && file.canModifyContent) {
                        OutlinedButton(onClick = { selected = null; connection.replace(file) }) {
                            Text("Elegir archivo de reemplazo")
                        }
                    }
                    if (file.canTrash) {
                        OutlinedButton(onClick = { selected = null; trash = file }) { Text("Mover a la papelera") }
                    }
                    if (!file.isBinary && !file.isFolder) {
                        Text("Documento nativo de Google. Puedes gestionar los permisos que Drive otorgue para el archivo.")
                    }
                }
            },
            confirmButton = { TextButton(onClick = { selected = null }) { Text("Cerrar") } }
        )
    }
    rename?.let { file ->
        DriveNameDialog("Cambiar nombre", file.name, { rename = null }) {
            rename = null
            connection.rename(file, it)
        }
    }
    trash?.let { file ->
        AlertDialog(
            onDismissRequest = { trash = null },
            title = { Text("¿Mover a la papelera?") },
            text = { Text("«${file.name}» se podrá recuperar desde la papelera de Google Drive.") },
            confirmButton = {
                TextButton(onClick = { trash = null; connection.trash(file) }) { Text("Mover a la papelera") }
            },
            dismissButton = { TextButton(onClick = { trash = null }) { Text("Cancelar") } }
        )
    }
}

@Composable
private fun DriveUploadCard(upload: DriveUpload) {
    val progress by animateFloatAsState(
        targetValue = upload.progress,
        animationSpec = tween(260),
        label = "drive-upload-progress"
    )
    val status = when (upload.status) {
        DriveUploadStatus.UPLOADING -> if (upload.progress >= 1f) "Confirmando con Google Drive…" else "Subiendo archivo"
        DriveUploadStatus.COMPLETE -> "Subida completada"
        DriveUploadStatus.FAILED -> "No se pudo subir"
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
private fun UploadDetails(timestamp: String, device: String?) {
    val date = remember(timestamp) { GoogleDrive.formatUploadTime(timestamp) }
    Text(
        listOfNotNull(date, device?.let { "Desde $it" }).joinToString(" · "),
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
                label = { Text("Nombre") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
        },
        confirmButton = { TextButton(enabled = name.isNotBlank(), onClick = { onSave(name.trim()) }) { Text("Guardar") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancelar") } }
    )
}


@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun BackupsInbox(
    connection: DriveConnection, deviceName: String, send: (suspend (PickedTestFile) -> Unit)?, onBack: () -> Unit
) {
    var opened by remember { mutableStateOf<ReceivedBackup?>(null) }
    var remove by remember { mutableStateOf<ReceivedBackup?>(null) }
    LaunchedEffect(connection) { connection.loadReceived() }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("Recibidos", style = MaterialTheme.typography.titleLarge)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedButton(onClick = onBack) { Text("Volver a Drive") }
                Button(enabled = !connection.busy, onClick = connection::importBackup) { Text("Importar ZIP") }
                TextButton(enabled = !connection.busy, onClick = connection::loadReceived) { Text("Actualizar") }
            }
            if (connection.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
            if (connection.message.isNotBlank()) SelectionContainer { Text(connection.message) }
            if (connection.received.isEmpty()) Text("Aquí aparecen los ZIP descargados de Drive o importados.")
            connection.received.forEach { backup ->
                HorizontalDivider()
                BackupGameHeading(backup.games.firstOrNull(), backup.name)
                Text("${backup.source} · ${backup.transport} · ${GoogleDrive.formatUploadTime(backup.receivedAt)}")
                backup.issue?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedButton(onClick = { opened = backup }) { Text("Abrir") }
                    TextButton(enabled = !connection.busy, onClick = { remove = backup }) { Text("Quitar copia local") }
                }
            }
        }
    }
    opened?.let { backup -> BackupDetails(connection, backup, deviceName, send) { opened = null } }
    remove?.let { backup ->
        AlertDialog(
            onDismissRequest = { remove = null },
            title = { Text("¿Quitar esta copia local?") },
            text = { Text(backup.name) },
            confirmButton = {
                TextButton(onClick = { remove = null; connection.deleteBackup(backup) }) { Text("Quitar") }
            },
            dismissButton = { TextButton(onClick = { remove = null }) { Text("Cancelar") } }
        )
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun BackupDetails(
    connection: DriveConnection, backup: ReceivedBackup, deviceName: String,
    send: (suspend (PickedTestFile) -> Unit)?, onClose: () -> Unit
) {
    var game by remember(backup.id) { mutableStateOf(backup.games.firstOrNull()) }
    var selected by remember(game) { mutableStateOf(game?.profiles?.filter { it.id != "common" }?.map { it.id }?.toSet().orEmpty()) }
    var slot by remember(backup.id) { mutableStateOf(false) }
    var name by remember(backup.id) { mutableStateOf("") }
    var update by remember(backup.id) { mutableStateOf(false) }
    var replaceAll by remember(backup.id) { mutableStateOf(false) }
    AlertDialog(
        onDismissRequest = onClose,
        title = { BackupGameHeading(game, backup.name) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("${backup.source} · ${backup.transport}")
                Text("Recibido · ${GoogleDrive.formatUploadTime(backup.receivedAt)}")
                backup.originalAt?.let { Text("Fecha en Drive · ${GoogleDrive.formatUploadTime(it)}") }
                backup.issue?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                if (backup.games.size > 1) FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    backup.games.forEach { option ->
                        OutlinedButton(onClick = { game = option }) { Text(option.name) }
                    }
                }
                game?.let { current ->
                    Text("Juego ${current.id}")
                    current.profiles.forEach { profile ->
                        OutlinedButton(onClick = {
                            selected = if (profile.id in selected) selected - profile.id else selected + profile.id
                        }) { Text((if (profile.id in selected) "✓ " else "") + profile.name) }
                    }
                }
                if (slot) {
                    OutlinedTextField(value = name, onValueChange = { name = it }, label = { Text("Nombre del slot") },
                        placeholder = { Text("Vacío para asignar Slot 1, Slot 2…") }, singleLine = true)
                    OutlinedButton(onClick = { update = !update; replaceAll = false }) {
                        Text(if (update) "Actualizar slot existente" else "Crear slot")
                    }
                    if (update) OutlinedButton(onClick = { replaceAll = !replaceAll }) {
                        Text(if (replaceAll) "Reemplazar slot completo" else "Conservar los demás perfiles")
                    }
                }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedButton(enabled = !connection.busy, onClick = {
                        connection.exportBackup(backup, null, emptySet())
                        onClose()
                    }) { Text("Exportar carpeta") }
                    OutlinedButton(enabled = selected.isNotEmpty() && !connection.busy, onClick = {
                        connection.exportBackup(backup, game, selected)
                        onClose()
                    }) { Text("Exportar selección") }
                    if (canShareReceivedBackup) OutlinedButton(enabled = !connection.busy, onClick = {
                        connection.exportBackup(backup, game?.takeIf { selected.isNotEmpty() }, selected, share = true)
                        onClose()
                    }) { Text("Compartir ZIP") }
                    if (send != null) OutlinedButton(enabled = !connection.busy && backup.issue == null, onClick = {
                        connection.sendBackup(backup, game?.takeIf { selected.isNotEmpty() }, selected, send)
                        onClose()
                    }) { Text("Enviar por red local") }
                    if (!slot && connection.account != null) {
                        Button(enabled = selected.isNotEmpty() && !connection.busy, onClick = { slot = true }) { Text("Guardar en slot") }
                    }
                }
            }
        },
        confirmButton = {
            if (slot) Button(enabled = selected.isNotEmpty() && (!update || name.isNotBlank()) && !connection.busy, onClick = {
                game?.let { connection.uploadSlot(backup, it, selected, name, update, replaceAll, deviceName) }
                onClose()
            }) { Text(if (replaceAll) "Confirmar reemplazo" else if (update) "Actualizar slot" else "Crear slot") }
        },
        dismissButton = { TextButton(onClick = onClose) { Text("Cerrar") } }
    )
}


@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun DriveIncidents(connection: DriveConnection, onBack: () -> Unit) {
    val incident = connection.incident
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(20.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("Incidencias", style = MaterialTheme.typography.titleLarge)
            OutlinedButton(onClick = onBack) { Text("Volver a Drive") }
            if (connection.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
            if (incident == null) Text("No hay operaciones pendientes de reintentar.")
            else {
                Text(GoogleDrive.formatUploadTime(incident.time))
                SelectionContainer { Text(incident.reason, color = MaterialTheme.colorScheme.error) }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(enabled = !connection.busy, onClick = connection::retryIncident) { Text("Reintentar") }
                    OutlinedButton(enabled = !connection.busy, onClick = connection::dismissIncident) { Text("Cancelar") }
                    TextButton(enabled = !connection.busy, onClick = connection::saveIncidentLog) { Text("Guardar log") }
                }
            }
            if (connection.message.isNotBlank() && connection.message != incident?.reason) Text(connection.message)
        }
    }
}
