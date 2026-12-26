package com.cremacloud.core

import com.cremacloud.testtransfer.getClientDownloadsDirectory
import com.cremacloud.testtransfer.LanSaveTree
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.testtransfer.TransferredFileRecord
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.security.MessageDigest
import java.time.Instant
import java.util.Properties
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

internal expect fun openReceivedInput(path: String): java.io.InputStream?
internal expect fun publishBackupFolder(folder: File): String?

internal actual object ReceivedBackups {
    private val lock = Mutex()
    private val folderWrites = Any()
    private const val MaxInflated = 128L * 1024 * 1024
    private const val MaxEntries = 8192
    private val titlePath = Regex("([^/]+)/([^/]+)/mlc01/usr/save/([0-9a-fA-F]{8})/([0-9a-fA-F]{8})/user/(common|[0-9a-fA-F]{8})(?:/.*)?")
    private val suffix = Regex("""\s+\[[0-9a-fA-F]{8}\]$""")
    private val idPattern = Regex("[0-9a-f]{64}")

    private fun root() = File(getClientDownloadsDirectory(), "CreamCloud-Recibidos")

    private fun folder(id: String): File {
        require(idPattern.matches(id))
        return File(root(), id)
    }

    private fun read(dir: File): ReceivedBackup {
        val meta = Properties().apply { File(dir, "receipt.properties").inputStream().use(::load) }
        val games = meta.getProperty("games", "0").toInt().let { count -> (0 until count).map { i ->
            val profiles = meta.getProperty("$i.profiles").toInt()
            BackupGame(meta.getProperty("$i.id"), meta.getProperty("$i.name"), (0 until profiles).map { j ->
                BackupProfile(meta.getProperty("$i.$j.id"), meta.getProperty("$i.$j.name"))
            })
        } }
        return ReceivedBackup(dir.name, meta.getProperty("name"), meta.getProperty("source"),
            meta.getProperty("transport"), meta.getProperty("receivedAt"), meta.getProperty("originalAt"),
            games, meta.getProperty("issue"),
            File(dir, "slot-note.txt").takeIf { it.isFile }?.readText())
    }

    actual suspend fun ingestLan(record: TransferredFileRecord): Boolean = withContext(Dispatchers.IO) {
        val path = record.savedPath ?: return@withContext false
        val key = record.sha256.lowercase()
        if (!record.sha256Valid || !idPattern.matches(key) ||
            record.sizeBytes <= 0 || record.sizeBytes > MAX_DRIVE_FILE_BYTES) return@withContext false
        if (record.mimeType == LanSaveTree.MIME) return@withContext folder(key).isDirectory
        // An account received by upload OR download has already been indexed. Its path
        // is a receipt DIRECTORY, not a media file/SAF URI. Signal a live library refresh.
        if (record.storageCategory == com.cremacloud.testtransfer.ACCOUNTS_FOLDER &&
            File(folder(key), "receipt.properties").isFile && archiveFile(key).length() == record.sizeBytes.toLong())
            return@withContext true
        if (!record.filename.endsWith(".zip",true)) return@withContext false
        val marker = File(root(), ".seen-$key")
        if (marker.exists()) return@withContext false
        val source = openReceivedInput(path) ?: return@withContext false
        val bytes = source.use { input ->
            val result = ByteArray(record.sizeBytes)
            var read = 0
            while (read < result.size) {
                val n = input.read(result, read, result.size - read)
                if (n < 1) return@withContext false
                read += n
            }
            if (input.read() != -1) return@withContext false
            result
        }
        val actual = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }
        if (actual != key || (!AccountBackups.isAccountZip(bytes) && inspectZip(bytes).isEmpty())) return@withContext false
        add(record.filename, bytes, record.peerDeviceName ?: record.peerName,
            record.transport?.storageLabel ?: "Red local", record.timestamp)
        marker.createNewFile()
        true
    }

    private fun writeReceipt(
        temp: File, paths: List<String>, name: String, source: String, transport: String, at: String?
    ) {
        val games = linkedMapOf<String, Pair<String, MutableMap<String, BackupProfile>>>()
        for (path in paths) {
            val (game, label, high, low, profile) = LanSaveTree.savePath.matchEntire(path)!!.destructured
            val profileId = profile.lowercase()
            val profileName = if (profileId == "common") "Datos compartidos" else label.replace(suffix, "")
            games.getOrPut((high + low).lowercase()) { game to linkedMapOf() }.second
                .putIfAbsent(profileId, BackupProfile(profileId, profileName))
        }
        val meta = Properties().apply {
            setProperty("name", name)
            setProperty("source", source)
            setProperty("transport", transport)
            setProperty("receivedAt", Instant.now().toString())
            at?.let { setProperty("originalAt", it) }
            setProperty("games", games.size.toString())
            games.entries.forEachIndexed { i, (id, data) ->
                setProperty("$i.id", id)
                setProperty("$i.name", data.first)
                setProperty("$i.profiles", data.second.size.toString())
                data.second.values.forEachIndexed { j, profile ->
                    setProperty("$i.$j.id", profile.id)
                    setProperty("$i.$j.name", profile.name)
                }
            }
        }
        File(temp, "receipt.properties").outputStream().use { meta.store(it, null) }
    }

    // Offline profiles stream directly to the receipt, independently of the LAN packet limit.
    internal fun receiveProfile(
        name: String, source: String, items: List<SaveItem>, receiptRoot: File = root(),
        transport: String = "Extraído del emulador", expectedSnapshot: Map<String, String>? = null
    ): ReceivedBackup = synchronized(folderWrites) {
        check(receiptRoot.isDirectory || receiptRoot.mkdirs())
        val temp = Files.createTempDirectory(receiptRoot.toPath(), ".receiving-").toFile()
        try {
            val files = File(temp, "files")
            val hashes = sortedMapOf<String, String>()
            val names = hashSetOf<String>()
            for (entry in items) {
                check(names.add(entry.path.lowercase())) { tr("core_save_repeated_path") }
                val file = File(files, entry.path)
                check(file.canonicalPath.startsWith(files.canonicalPath + File.separator))
                if (entry.directory) {
                    check(file.isDirectory || file.mkdirs())
                } else {
                    check(file.parentFile?.let { it.isDirectory || it.mkdirs() } == true && file.createNewFile())
                    hashes[entry.path] = file.outputStream().use { out ->
                        checkNotNull(entry.open).invoke().saveDigest(out)
                    }
                }
            }
            check(hashes.isNotEmpty())
            if (expectedSnapshot != null) {
                fun shape(values: List<SaveItem>, digests: Map<String, String>) = values.associate {
                    it.path.split('/').drop(9).joinToString("/") to
                        if (it.directory) "" else checkNotNull(digests[it.path])
                }.filterKeys { it.isNotEmpty() }
                // The archive must match the exact live snapshot captured before the restore.
                check(shape(items, hashes) == expectedSnapshot) { tr("core_previous_copy_verify_failed") }
                val observed = localItems(files)
                val observedHashes = observed.filterNot { it.directory }
                    .associate { it.path to checkNotNull(it.open).invoke().saveDigest() }
                check(shape(observed, observedHashes) == expectedSnapshot) { tr("core_previous_copy_verify_failed") }
            }
            val id = profileDigest(hashes)
            check(profileDigest(localItems(files)) == id) { tr("core_save_backup_verify") }
            val target = File(receiptRoot, id)
            if (target.isDirectory) {
                val storedItems = localItems(File(target, "files"))
                check(profileDigest(storedItems) == id) { tr("core_saved_copy_changed") }
                if (expectedSnapshot != null) {
                    val storedShape = storedItems.associate {
                        it.path.split('/').drop(9).joinToString("/") to
                            if (it.directory) "" else checkNotNull(it.open).invoke().saveDigest()
                    }.filterKeys { it.isNotEmpty() }
                    check(storedShape == expectedSnapshot) { tr("core_previous_copy_verify_failed") }
                }
            } else {
                File(temp, "profile.sha256").writeText(id)
                writeReceipt(temp, items.filterNot { it.directory }.map { it.path }, name, source,
                    transport, null)
                Files.move(temp.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE)
            }
            read(target)
        } finally {
            temp.deleteRecursively()
        }
    }

    internal fun receiveSafetyProfile(
        user: CemuEntry, game: CemuTitle, profile: String, label: String,
        source: String, expected: Map<String, String>, receiptRoot: File = root()
    ): ReceivedBackup {
        val items = gatherProfile(user, game, profile, includeCommon = false, label = label)
        return receiveProfile(
            "${game.name}.zip", source, items, receiptRoot,
            transport = "Antes de restaurar", expectedSnapshot = expected
        )
    }

    private fun profileDigest(hashes: Map<String, String>): String {
        val digest = MessageDigest.getInstance("SHA-256")
        for ((path, hash) in hashes) digest.update("$hash $path\n".encodeToByteArray())
        return digest.digest().joinToString("") { "%02x".format(it) }
    }

    private fun profileDigest(items: List<SaveItem>): String = profileDigest(
        items.filterNot { it.directory }.associate { it.path to checkNotNull(it.open).invoke().saveDigest() }.toSortedMap()
    )

    private fun localItems(files: File): List<SaveItem> = buildList {
        fun visit(dir: CemuEntry, prefix: String, depth: Int) {
            check(depth <= 41)
            for (item in dir.saveChildren()) {
                val path = prefix + item.name
                if (depth >= 8) add(SaveItem(path, if (item.directory) null else item::input))
                else check(item.directory)
                if (item.directory) visit(item, "$path/", depth + 1)
            }
        }
        check(files.isDirectory && !Files.isSymbolicLink(files.toPath()))
        visit(LocalCemuEntry(files), "", 0)
    }

    internal suspend fun saveItems(id: String, receiptRoot: File = root()): List<SaveItem> {
        require(idPattern.matches(id))
        val target = File(receiptRoot, id)
        check(!Files.isSymbolicLink(target.toPath()))
        val files = File(target, "files")
        if (!files.isDirectory) return LanSaveTree.decode(tree(id, null, emptySet())).map { it.saveItem() }
        val items = localItems(files)
        if (File(target, "profile.sha256").isFile) {
            check(profileDigest(items) == id) { tr("core_backup_contents_changed") }
        }
        return items
    }

    fun receiveTree(name: String, bytes: ByteArray, source: String, transport: String, at: String? = null,
                    receiptRoot: File = root()): Pair<ReceivedBackup, File> {
        val entries = LanSaveTree.decode(bytes)
        val id = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }
        val target = File(receiptRoot, id)
        val contents = File(target, "files")
        return synchronized(folderWrites) {
            if (!target.isDirectory) {
                check(receiptRoot.isDirectory || receiptRoot.mkdirs()) { tr("core_received_folder_failed") }
                val temp = Files.createTempDirectory(receiptRoot.toPath(), ".receiving-").toFile()
                try {
                    LanSaveTree.writeFolder(entries, File(temp, "files"))
                    writeReceipt(temp, entries.filterNot { it.directory }.map { it.path }, name, source, transport, at)
                    Files.move(temp.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE)
                } finally {
                    temp.deleteRecursively()
                }
            }
            val displayedRoot = contents.listFiles()?.singleOrNull()?.takeIf { it.isDirectory } ?: contents
            read(target) to displayedRoot
        }
    }

    actual suspend fun addTree(name: String, bytes: ByteArray, source: String, transport: String, originalAt: String?) =
        withContext(Dispatchers.IO) { receiveTree(name, bytes, source, transport, originalAt).first }

    private fun writeDecoration(id: String, name: String, bytes: ByteArray) {
        val dir = folder(id)
        check(dir.isDirectory) { tr("core_backup_not_found") }
        val temporary = Files.createTempFile(dir.toPath(), ".detalle-", ".tmp")
        try {
            Files.write(temporary, bytes)
            Files.move(temporary, dir.resolve(name).toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
        } finally {
            Files.deleteIfExists(temporary)
        }
    }

    actual suspend fun setNote(id: String, note: String): Unit = withContext(Dispatchers.IO) {
        lock.withLock { writeDecoration(id, "slot-note.txt", note.take(MAX_DRIVE_SLOT_NOTE).encodeToByteArray()) }
    }

    actual suspend fun list(): List<ReceivedBackup> = withContext(Dispatchers.IO) {
        lock.withLock {
            root().listFiles().orEmpty().filter { it.isDirectory && idPattern.matches(it.name) }
                .mapNotNull { dir -> runCatching { read(dir) }.getOrNull() }.sortedByDescending { it.receivedAt }
        }
    }

    actual suspend fun add(
        name: String, bytes: ByteArray, source: String, transport: String, originalAt: String?
    ): ReceivedBackup = addZip(name,bytes,source,transport,originalAt,root())

    internal suspend fun receiveAccount(name: String, bytes: ByteArray, source: String, transport: String,
                                        at: String? = null, receiptRoot: File = root()): ReceivedBackup {
        require(AccountBackups.isTransferAccountZip(bytes)) { tr("core_account_zip_missing") }
        return addZip(name,bytes,source,transport,at,receiptRoot,true)
    }

    internal fun accountReceiptPath(id: String, receiptRoot: File = root()): String {
        require(idPattern.matches(id))
        return File(receiptRoot,id).absolutePath
    }

    private suspend fun addZip(
        name: String, bytes: ByteArray, source: String, transport: String, originalAt: String?,
        receiptRoot: File, accountTransfer: Boolean = false
    ): ReceivedBackup = withContext(Dispatchers.IO) {
        check(bytes.isNotEmpty() && bytes.size <= MAX_DRIVE_FILE_BYTES) { tr("core_file_empty_or_limit") }
        if (!accountTransfer) {
            val tree = LanSaveTree.forTransfer(PickedTestFile(name, "application/zip", bytes))
            if (tree.mimeType == LanSaveTree.MIME)
                return@withContext receiveTree(tree.filename, tree.bytes, source, transport, originalAt).first
        }
        val id = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }
        val isAccount = accountTransfer || AccountBackups.isAccountZip(bytes)
        val backup = lock.withLock {
            val target = File(receiptRoot,id)
            if (target.isDirectory) return@withLock read(target)
            val result = runCatching { if (isAccount) emptyList() else inspectZip(bytes) }
            val games = result.getOrDefault(emptyList())
            check(receiptRoot.isDirectory || receiptRoot.mkdirs()) { tr("core_received_folder_failed") }
            val temp = Files.createTempDirectory(receiptRoot.toPath(), ".receiving-").toFile()
            try {
                File(temp, "backup.zip").writeBytes(bytes)
                val meta = Properties().apply {
                    setProperty("name", name)
                    setProperty("source", source)
                    setProperty("transport", transport)
                    setProperty("receivedAt", Instant.now().toString())
                    originalAt?.let { setProperty("originalAt", it) }
                    if (!isAccount) {
                        (result.exceptionOrNull()?.message ?: if (games.isEmpty()) tr("core_zip_no_wiiu_saves") else null)
                            ?.let { setProperty("issue", it) }
                    }
                    setProperty("games", games.size.toString())
                    games.forEachIndexed { i, game ->
                        setProperty("$i.id", game.id)
                        setProperty("$i.name", game.name)
                        setProperty("$i.profiles", game.profiles.size.toString())
                        game.profiles.forEachIndexed { j, profile ->
                            setProperty("$i.$j.id", profile.id)
                            setProperty("$i.$j.name", profile.name)
                        }
                    }
                }
                File(temp, "receipt.properties").outputStream().use { meta.store(it, null) }
                Files.move(temp.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE)
                read(target)
            } finally {
                temp.deleteRecursively()
            }
        }
        backup
    }

    actual suspend fun remove(id: String): Unit = withContext(Dispatchers.IO) {
        lock.withLock {
            val dir = folder(id)
            if (dir.exists()) {
                val discarded = File(dir.parentFile, ".discarded-$id")
                if (discarded.exists()) check(discarded.deleteRecursively()) { tr("core_old_file_cleanup_failed") }
                Files.move(dir.toPath(), discarded.toPath(), StandardCopyOption.ATOMIC_MOVE)
                discarded.deleteRecursively()
                onlineCacheRoot()?.resolve(id)?.deleteRecursively()
            }
        }
    }

    internal fun archiveFile(id: String) = File(folder(id), "backup.zip")

    actual suspend fun bytes(id: String): ByteArray = withContext(Dispatchers.IO) {
        lock.withLock {
            val directory = File(folder(id), "files")
            if (directory.isDirectory) LanSaveTree.exportZip(directory) else File(folder(id), "backup.zip").readBytes()
        }
    }

    actual suspend fun tree(id: String, game: BackupGame?, profiles: Set<String>): ByteArray = withContext(Dispatchers.IO) {
        lock.withLock {
            val directory = File(folder(id), "files")
            val all = if (directory.isDirectory) {
                var total = 0L
                val entries = ArrayList<LanSaveTree.Entry>()
                for (file in directory.walkTopDown().drop(1)) {
                    val path = file.relativeTo(directory).invariantSeparatorsPath
                    val match = LanSaveTree.savePath.matchEntire(path) ?: continue
                    if (game != null && (!(match.groupValues[3] + match.groupValues[4]).equals(game.id,true) ||
                        match.groupValues[5].lowercase() !in profiles)) continue
                    total += if (file.isFile) file.length() else 0
                    check(total <= LanSaveTree.MAX_BYTES && entries.size < LanSaveTree.MAX_ENTRIES)
                    val data = if (file.isDirectory) ByteArray(0) else file.readBytes()
                    entries += LanSaveTree.Entry(path,file.isDirectory,data,0,data.size)
                }
                entries
            } else LanSaveTree.decode(LanSaveTree.fromZip(File(folder(id), "backup.zip").readBytes())).filter { entry ->
                val match = LanSaveTree.savePath.matchEntire(entry.path)!!
                game == null || ((match.groupValues[3] + match.groupValues[4]).equals(game.id,true) &&
                    match.groupValues[5].lowercase() in profiles)
            }
            LanSaveTree.encode(all).also { LanSaveTree.decode(it) }
        }
    }

    actual suspend fun exportFolder(backup: ReceivedBackup, game: BackupGame?, profiles: Set<String>): String =
        withContext(Dispatchers.IO) {
            val entries = LanSaveTree.decode(tree(backup.id, game, profiles))
            val parent = File(getClientDownloadsDirectory(), "Saves").apply { mkdirs() }
            val title = backup.name.replace(Regex("(?i)\\.zip$"), "").replace(Regex("[^\\p{L}\\p{N} ._-]"), "_")
                .trim(' ', '.').take(80).ifBlank { "Guardado" }
            val name = "$title-${java.util.UUID.randomUUID().toString().take(8)}"
            val temp = Files.createTempDirectory(parent.toPath(), ".exporting-").toFile()
            try {
                val source = File(temp, name)
                LanSaveTree.writeFolder(entries, source)
                val external = publishBackupFolder(source)
                if (external != null) external else {
                    val destination = File(parent,name)
                    Files.move(source.toPath(),destination.toPath(),StandardCopyOption.ATOMIC_MOVE)
                    destination.absolutePath
                }
            } finally {
                temp.deleteRecursively()
            }
        }

    actual suspend fun inspect(bytes: ByteArray): List<BackupGame> = withContext(Dispatchers.IO) { inspectZip(bytes) }

    private fun inspectZip(bytes: ByteArray): List<BackupGame> {
        val games = linkedMapOf<String, Pair<String, MutableMap<String, BackupProfile>>>()
        walk(bytes) { entry, _, match ->
            if (entry.isDirectory || match == null) return@walk
            val (game, label, high, low, profile) = match.destructured
            val key = (high + low).lowercase()
            val id = profile.lowercase()
            val name = if (id == "common") "Datos compartidos" else label.replace(suffix, "")
            games.getOrPut(key) { game to linkedMapOf() }.second.putIfAbsent(id, BackupProfile(id, name))
        }
        return games.map { (id, data) -> BackupGame(id, data.first, data.second.values.toList()) }
    }

    actual suspend fun select(bytes: ByteArray, game: BackupGame, profiles: Set<String>): ByteArray =
        withContext(Dispatchers.IO) {
            check(profiles.isNotEmpty()) { tr("core_select_one_profile") }
            writeFiltered { output, names ->
                append(bytes, output, names, game.id, profiles::contains)
            }
        }

    actual suspend fun merge(base: ByteArray, update: ByteArray, game: BackupGame): ByteArray =
        withContext(Dispatchers.IO) {
            val legacy = LanSaveTree.toLegacyZip(base)
            val original = inspectZip(legacy).singleOrNull()
            check(original?.id == game.id) { tr("core_slot_other_game") }
            val selected = game.profiles.map { it.id }.toSet()
            writeFiltered { output, names ->
                append(legacy, output, names, game.id) { it !in selected }
                append(LanSaveTree.toLegacyZip(update), output, names, game.id, selected::contains)
            }
        }

    private fun writeFiltered(write: (ZipOutputStream, MutableSet<String>) -> Unit): ByteArray {
        val bytes = object : ByteArrayOutputStream() {
            override fun write(buffer: ByteArray, offset: Int, length: Int) {
                check(count + length <= MAX_DRIVE_FILE_BYTES) { tr("core_backup_over_32") }
                super.write(buffer, offset, length)
            }
        }
        ZipOutputStream(bytes).use { write(it, hashSetOf()) }
        return bytes.toByteArray()
    }

    private fun append(
        bytes: ByteArray, output: ZipOutputStream, names: MutableSet<String>, gameId: String,
        keep: (String) -> Boolean
    ) {
        walk(bytes) { entry, read, match ->
            if (match == null) return@walk
            val (_, _, high, low, profile) = match.destructured
            if (!(high + low).equals(gameId, true) || !keep(profile.lowercase())) return@walk
            if (!names.add(entry.name)) return@walk
            output.putNextEntry(ZipEntry(entry.name))
            read { buffer, count -> output.write(buffer, 0, count) }
            output.closeEntry()
        }
    }

    private fun walk(
        bytes: ByteArray,
        visitor: (ZipEntry, ((ByteArray, Int) -> Unit) -> Unit, MatchResult?) -> Unit
    ) {
        check(bytes.size >= 22 && bytes[0] == 0x50.toByte() && bytes[1] == 0x4b.toByte()) { tr("core_not_zip") }
        var inflated = 0L
        var count = 0
        val names = hashSetOf<String>()
        val buffer = ByteArray(16 * 1024)
        ZipInputStream(ByteArrayInputStream(bytes)).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
                val name = entry.name
                check(++count <= MaxEntries && name.length <= 1024 &&
                    !name.contains('\\') && !name.contains(':') &&
                    name.trimEnd('/').split('/').none { it.isEmpty() || it == "." || it == ".." } &&
                    names.add(name)) { tr("core_zip_invalid_paths") }
                val read: ((ByteArray, Int) -> Unit) -> Unit = { write ->
                    while (true) {
                        val n = zip.read(buffer)
                        if (n < 0) break
                        inflated += n
                        check(inflated <= MaxInflated) { tr("core_zip_uncompressed_limit") }
                        write(buffer, n)
                    }
                }
                visitor(entry, read, titlePath.matchEntire(name.trimEnd('/')))
                read { _, _ -> }
                zip.closeEntry()
            }
        }
        check(count > 0) { tr("core_zip_empty_or_unreadable") }
    }
}
