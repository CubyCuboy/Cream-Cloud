package com.cremacloud.core

import com.cremacloud.testtransfer.LanSaveTree
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.StringReader
import java.io.InputStream
import java.io.OutputStream
import java.nio.file.Files
import java.nio.file.LinkOption.NOFOLLOW_LINKS
import java.nio.file.StandardCopyOption.ATOMIC_MOVE
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
import javax.xml.parsers.DocumentBuilderFactory
import org.w3c.dom.Element
import org.xml.sax.InputSource
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

internal interface CemuEntry {
    val name: String
    val location: String
    val storageId: String get() = location
    val directory: Boolean
    fun children(): List<CemuEntry>
    fun input(): InputStream
    fun output(): OutputStream
    fun create(name: String, directory: Boolean): CemuEntry
    fun rename(name: String)
    fun delete()
    fun child(name: String): CemuEntry? {
        val matches = children().filter { it.name.equals(name, true) }
        check(matches.size <= 1) { "Nombre duplicado en $location." }
        return matches.firstOrNull()
    }
    fun path(vararg names: String): CemuEntry? = names.fold(this as CemuEntry?) { entry, name -> entry?.child(name) }
}

internal class LocalCemuEntry(private val file: File) : CemuEntry {
    override val name get() = file.name
    override val location get() = file.absolutePath
    override val directory get() = Files.isDirectory(file.toPath(), NOFOLLOW_LINKS)
    override val storageId get() = file.canonicalPath
    override fun children(): List<CemuEntry> = if (!directory) emptyList() else
        checkNotNull(file.listFiles()) { "No se pudo leer $location." }.map {
            check(!Files.isSymbolicLink(it.toPath())) { "La ruta contiene enlaces simbólicos." }
            LocalCemuEntry(it)
        }
    override fun input() = file.inputStream()
    override fun output() = file.outputStream()
    override fun create(name: String, directory: Boolean): CemuEntry {
        val path = File(file, name).toPath()
        if (directory) Files.createDirectory(path) else Files.createFile(path)
        return LocalCemuEntry(path.toFile())
    }
    override fun rename(name: String) {
        val target = File(file.parentFile, name)
        check(!Files.exists(target.toPath(), NOFOLLOW_LINKS)) { "El destino cambió durante la restauración." }
        Files.move(file.toPath(), target.toPath(), ATOMIC_MOVE)
    }
    override fun delete() {
        check(file.deleteRecursively()) { "No se pudo quitar el directorio temporal." }
    }
}

internal expect fun resolveCemuEntry(path: String, emulator: WiiUEmulator = CemuSaves.selectedEmulator()): CemuEntry?
internal expect fun cemuCandidates(emulator: WiiUEmulator): List<String>
internal expect fun isCemuRunning(): Boolean

internal fun cemuXmlValue(entry: CemuEntry?, tag: String): String? = cemuXml(entry)?.value(tag)

private fun Element.value(tag: String): String? =
    getElementsByTagName(tag).item(0)?.textContent?.trim()?.takeIf { it.isNotBlank() }

private fun cemuXml(entry: CemuEntry?): Element? {
    if (entry == null || entry.directory) return null
    return runCatching {
        val xml = entry.input().use { input ->
            val output = ByteArrayOutputStream()
            val buffer = ByteArray(8192)
            while (true) {
                val size = input.read(buffer)
                if (size < 0) break
                check(output.size() + size <= 8 * 1024 * 1024)
                output.write(buffer, 0, size)
            }
            output.toString(Charsets.UTF_8.name()).removePrefix("\uFEFF")
        }
        check(!xml.contains("<!DOCTYPE", ignoreCase = true))
        val reader = InputSource(StringReader(xml))
        DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(reader).documentElement
    }.getOrNull()
}

internal actual object CemuSaves {
    private val operations = Mutex()
    private val partId = Regex("[0-9a-fA-F]{8}")
    private val titleId = Regex("[0-9a-fA-F]{16}")
    private fun emulatorPreference() = File(getPlatformInfo().defaultStorageRoot, "wiiu-emulator.txt")

    actual fun selectedEmulator(): WiiUEmulator =
        runCatching { WiiUEmulator.valueOf(emulatorPreference().readText().trim()) }.getOrNull()
            ?.takeIf { it in emulatorOptions() } ?: WiiUEmulator.CEMU

    actual suspend fun selectEmulator(emulator: WiiUEmulator): CemuInstall? = withContext(Dispatchers.IO) {
        val install = operations.withLock {
            require(emulator in emulatorOptions())
            val file = emulatorPreference()
            val parent = checkNotNull(file.parentFile)
            check(parent.isDirectory || parent.mkdirs())
            file.writeText(emulator.name)
            resolveMlcAndBase(emulator)?.let { (root, base) -> inventory(root, base, emulator) }
        }
        install
    }

    private fun preferenceFor(emulator: WiiUEmulator) = File(getPlatformInfo().defaultStorageRoot,
        if (emulator == WiiUEmulator.FRACTAL) "fractal-mlc.txt" else "cemu-mlc.txt")

    private fun preference() = preferenceFor(selectedEmulator())

    private fun mlcWithBase(path: String, emulator: WiiUEmulator): Pair<CemuEntry, CemuEntry?>? {
        val entry = resolveCemuEntry(path, emulator) ?: return null
        if (entry.path("usr", "save")?.directory == true || entry.path("usr", "title")?.directory == true) {
            val base = if (entry is LocalCemuEntry && entry.name.equals("mlc01", true)) {
                runCatching { File(entry.location).parentFile?.let(::LocalCemuEntry) }.getOrNull()
            } else null
            return entry to base
        }
        val customMlc = if (entry is LocalCemuEntry) cemuXmlValue(entry.child("settings.xml"), "mlc_path")?.let {
            val path = File(it)
            val folder = if (path.isAbsolute) path else File(entry.location, it)
            resolveCemuEntry(folder.absolutePath, emulator)
        } else null
        val childMlc = (customMlc ?: entry.child("mlc01"))?.takeIf {
            it.path("usr", "save")?.directory == true || it.path("usr", "title")?.directory == true
        } ?: return null
        return childMlc to entry
    }

    internal fun resolveMlcAndBase(emulator: WiiUEmulator = selectedEmulator()): Pair<CemuEntry, CemuEntry?>? {
        val configured = configuredRoot(emulator)
        val result = if (configured != null) mlcWithBase(configured, emulator) else {
            cemuCandidates(emulator).mapNotNull { runCatching { mlcWithBase(it, emulator) }.getOrNull() }
                .distinctBy { it.first.storageId }.singleOrNull()
        }
        if (result != null) checkDistinctRoot(result.first, emulator)
        return result
    }

    private fun configuredRoot(emulator: WiiUEmulator): String? =
        preferenceFor(emulator).takeIf { it.isFile }?.readText()?.trim()?.takeIf { it.isNotEmpty() }

    private fun checkDistinctRoot(root: CemuEntry, emulator: WiiUEmulator) {
        for (other in emulatorOptions().filterNot { it == emulator }) {
            val path = configuredRoot(other) ?: continue
            val id = runCatching { mlcWithBase(path, other)?.first?.storageId }.getOrNull()
            check(root.storageId != id) { "Esta carpeta ya se usa con ${other.label}. Elige otra ubicación." }
        }
    }

    actual suspend fun scan(): CemuInstall? = withContext(Dispatchers.IO) {
        val emulator = selectedEmulator()
        val install = operations.withLock { resolveMlcAndBase(emulator)?.let { (root, base) -> inventory(root, base, emulator) } }
        install
    }

    actual suspend fun inspect(): List<EmulatorInventory> = withContext(Dispatchers.IO) {
        val options = emulatorOptions()
        operations.withLock {
            options.map { emulator ->
                kotlinx.coroutines.currentCoroutineContext().ensureActive()
                val installed = isEmulatorInstalled(emulator)
                try {
                    val result = resolveMlcAndBase(emulator)?.let { (root, base) -> inventory(root, base, emulator) }
                    EmulatorInventory(emulator, installed || result != null, result)
                } catch (cancel: kotlinx.coroutines.CancellationException) {
                    throw cancel
                } catch (_: Exception) {
                    EmulatorInventory(emulator, installed, null, accessUnavailable = true)
                }
            }
        }
    }

    actual suspend fun configure(path: String): CemuInstall = configureFor(selectedEmulator(), path)

    actual suspend fun configureFor(emulator: WiiUEmulator, path: String): CemuInstall = withContext(Dispatchers.IO) {
        require(emulator in emulatorOptions())
        val install = operations.withLock {
            val (entry, base) = mlcWithBase(path, emulator) ?: error("Elige mlc01 o la carpeta de ${emulator.label} que la contiene. Debe incluir usr/save o usr/title.")
            checkDistinctRoot(entry, emulator)
            val result = inventory(entry, base, emulator)
            val file = preferenceFor(emulator)
            val parent = checkNotNull(file.parentFile)
            check(parent.isDirectory || parent.mkdirs()) { "No se pudo guardar la ubicación de Cemu." }
            val temp = Files.createTempFile(parent.toPath(), ".cemu-", ".tmp")
            try {
                temp.toFile().writeText(path)
                Files.move(temp, file.toPath(), REPLACE_EXISTING, ATOMIC_MOVE)
            } finally {
                Files.deleteIfExists(temp)
            }
            result
        }
        install
    }

    internal fun inventory(
        root: CemuEntry, base: CemuEntry?, emulator: WiiUEmulator = WiiUEmulator.CEMU
    ): CemuInstall {
        val accountFolders = root.path("usr", "save", "system", "act")?.children().orEmpty()
        val profileNames = linkedMapOf<String, String>()
        for (entry in accountFolders.filter { it.directory && persistentProfileId.matches(it.name) }) {
            // Only use the existence of the account record. Never open its contents.
            if (entry.child("account.dat")?.directory != false) continue
            val id = entry.name.lowercase()
            check(profileNames.put(id, "Perfil $id") == null) { "Perfil duplicado en la instalación." }
        }
        val settings = cemuXml(base?.child("settings.xml"))
        val configuredId = (settings?.getElementsByTagName("Account")?.item(0) as? Element)?.value("PersistentId")
        val active = configuredId?.let {
            if (it.startsWith("0x", true)) it.drop(2).toUIntOrNull(16) else it.toUIntOrNull()
        }?.toString(16)?.takeIf { it in profileNames }
        val titles = linkedMapOf<String, CemuTitle>()
        val installed = root.path("usr", "title", "00050000")
        for (game in installed?.children().orEmpty().filter { it.directory && partId.matches(it.name) }) {
            val id = "00050000" + game.name.lowercase()
            if (game.path("code", "app.xml") == null && game.child("code")?.children().orEmpty()
                    .none { !it.directory && it.name.endsWith(".rpx", true) }) continue
            titles[id] = identifyTitle(id, game)
        }

        for ((id, name) in cachedGames(base)) {
            val current = titles[id]
            if (current == null || current.name == id) {
                titles[id] = (current ?: CemuTitle(id, id)).copy(name = name ?: id)
            }
        }

        val saves = root.path("usr", "save", "00050000")?.children().orEmpty()
            .filter { it.directory && partId.matches(it.name) }.associateBy { "00050000" + it.name.lowercase() }
        // Android can expose the MLC tree without exposing Cemu's external game library.
        val zeldaCodes = mapOf("101c9300" to "ALZJ", "101c9400" to "ALZE", "101c9500" to "ALZP")
        for ((low, code) in zeldaCodes) {
            val id = "00050000$low"
            val save = saves[id] ?: continue
            if (save.child("user")?.children().orEmpty().none {
                    it.directory && (partId.matches(it.name) || it.name.equals("common", true)) &&
                        it.children().isNotEmpty()
                }) continue
            val title = titles[id] ?: identifyTitle(id, save)
            titles[id] = title.copy(
                name = if (title.name == id) "The Legend of Zelda: Breath of the Wild" else title.name,
                productCode = title.productCode ?: "WUP-P-$code"
            )
        }
        // External games may have only a save visible through the granted folder.
        for ((id, save) in saves) {
            if (id !in titles && save.child("user")?.children().orEmpty().any {
                    it.directory && (persistentProfileId.matches(it.name) || it.name == "common") && it.children().isNotEmpty()
                }) titles[id] = identifyTitle(id, save)
        }
        val library = titles.values.map { title ->
            val save = saves[title.id]
            val metadata = identifyTitle(title.id, save)
            val profiles = save?.child("user")?.children().orEmpty()
                .filter { it.directory && (it.name.equals("common", true) || partId.matches(it.name)) && it.children().isNotEmpty() }
                .map { it.name.lowercase() }.sorted()
            title.copy(
                name = title.name.takeUnless { it == title.id } ?: metadata.name,
                saves = profiles,
                productCode = title.productCode ?: metadata.productCode
            )
        }
        return CemuInstall(root.location, profileNames.map { CemuProfile(it.key, it.value) }.sortedBy { it.id },
            library.sortedBy { it.name }, emulator, root.storageId, active)
    }

    private fun identifyTitle(id: String, folder: CemuEntry?): CemuTitle {
        val metadata = cemuXml(folder?.path("meta", "meta.xml"))
        val name = listOf("shortname_es", "longname_es", "shortname_en", "longname_en", "shortname_ja", "longname_ja")
            .firstNotNullOfOrNull { metadata?.value(it) }?.replace(Regex("\\s+"), " ")
        val product = metadata?.value("product_code")?.takeIf(GameSeedCatalog::looksLikeCode)
        return CemuTitle(id, name ?: id, productCode = product)
    }

    private fun cachedGames(base: CemuEntry?): Map<String, String?> {
        if (base == null) return emptyMap()
        val modern = cemuXml(base.child("title_list_cache.xml"))
        val legacy = cemuXml(base.child("settings.xml"))?.getElementsByTagName("GameCache")?.item(0) as? Element
        val entries = listOfNotNull(modern?.getElementsByTagName("title"), legacy?.getElementsByTagName("Entry"))
        val result = linkedMapOf<String, String?>()
        for (list in entries) for (index in 0 until list.length) {
            val entry = list.item(index) as? Element ?: continue
            val id = if (entry.hasAttribute("titleId")) entry.getAttribute("titleId").lowercase()
                else entry.value("title_id")?.toULongOrNull()?.toString(16)?.padStart(16, '0')
            if (id == null || !titleId.matches(id) || !id.startsWith("00050000")) continue
            val path = entry.value("path") ?: continue
            if (!cachedGameExists(base, path)) continue
            val name = entry.value("custom_name") ?: entry.value("name")
            if (!result.containsKey(id) || result[id] == null) result[id] = name
        }
        return result
    }

    private fun cachedGameExists(base: CemuEntry, location: String): Boolean {
        val path = File(location)
        val game = if (base is LocalCemuEntry || path.isAbsolute) {
            val file = if (path.isAbsolute) path else File(base.location, location)
            if (!Files.exists(file.toPath(), NOFOLLOW_LINKS) || !file.canRead()) return false
            LocalCemuEntry(file)
        } else {
            val segments = location.replace('\\', '/').split('/').filter { it.isNotBlank() && it != "." }
            if (segments.isEmpty() || ".." in segments) return false
            base.path(*segments.toTypedArray()) ?: return false
        }
        return if (game.directory) game.path("code", "app.xml") != null ||
            game.child("code")?.children().orEmpty().any { it.name.endsWith(".rpx", true) }
        else game.name.substringAfterLast('.').lowercase() in setOf("rpx", "wua", "wux", "wud", "wuhb")
    }

    // Older callers still pass a mapping. Preserve only the true source in the backup.
    actual suspend fun consoleProfile(game: String, profile: String): String? = null

    private fun openInstall(expected: CemuInstall): Pair<CemuEntry, CemuInstall> {
        check(expected.emulator == selectedEmulator()) { "Cambió el emulador. Revisa el destino." }
        check(!isCemuRunning()) { "Cierra ${expected.emulator.label} antes de continuar." }
        val (root, base) = resolveMlcAndBase(expected.emulator)
            ?: error("Selecciona una carpeta accesible de ${expected.emulator.label}.")
        check(root.storageId == expected.rootId && root.location == expected.location) {
            "Cambió la instalación seleccionada. Actualiza los perfiles."
        }
        return root to inventory(root, base, expected.emulator)
    }

    actual suspend fun extract(
        game: CemuTitle, profile: String, consoleProfile: String, includeCommon: Boolean
    ): ReceivedBackup = extractGame(checkNotNull(scan()), game, profile, includeCommon)

    actual suspend fun extractGame(
        install: CemuInstall, game: CemuTitle, profile: String, includeCommon: Boolean
    ): ReceivedBackup = export(install, game, profile, includeCommon)

    actual suspend fun extractProfile(
        install: CemuInstall, profile: String, includeCommon: Boolean
    ): ReceivedBackup = export(install, null, profile, includeCommon)

    private suspend fun export(install: CemuInstall, game: CemuTitle?, profile: String, includeCommon: Boolean) =
        withContext(Dispatchers.IO) {
            operations.withLock {
                val (root, current) = openInstall(install)
                val entries = collectSaves(root, current, game, profile, includeCommon)
                val name = game?.name ?: "Perfil $profile"
                ReceivedBackups.receiveProfile("$name.zip", install.emulator.label, entries)
            }
        }

    actual suspend fun restore(backup: ReceivedBackup, game: BackupGame, source: String, target: String): String? =
        restoreProfile(checkNotNull(scan()), backup, listOf(game), source, target, false).singleOrNull()

    actual suspend fun restoreProfile(
        install: CemuInstall, backup: ReceivedBackup, games: List<BackupGame>,
        source: String, target: String, includeCommon: Boolean
    ): List<String> = withContext(Dispatchers.IO) {
        operations.withLock {
            val (root, current) = openInstall(install)
            check(games.all { it in backup.games } && backup.issue == null) { "El respaldo no coincide con la selección." }
            val entries = ReceivedBackups.saveItems(backup.id)
            restoreSaves(root, current, games, source, target, includeCommon, entries, install)
        }
    }
}

internal fun collectSaves(
    root: CemuEntry, current: CemuInstall, game: CemuTitle?, profile: String, includeCommon: Boolean
): List<SaveItem> {
    val account = current.profiles.singleOrNull { it.id == profile }
    require(account != null || profile == "common" && game != null) { "No se encontró el perfil de origen." }
    val selected = current.titles.filter { (game == null || game.id == it.id) && profile in it.saves }
    check(selected.isNotEmpty()) { "No hay partidas del perfil seleccionado." }
    return selected.flatMap { title ->
        val user = checkNotNull(root.path("usr","save","00050000",title.id.takeLast(8),"user"))
        gatherProfile(user, title, profile, includeCommon, account?.name ?: "Perfil")
    }
}

internal fun restoreSaves(
    root: CemuEntry, current: CemuInstall, games: List<BackupGame>, source: String, target: String,
    includeCommon: Boolean, entries: List<SaveItem>, expected: CemuInstall = current
): List<String> {
    require(root.storageId == expected.rootId && current.emulator == expected.emulator)
    require(games.isNotEmpty() && games.distinctBy { it.id }.size == games.size)
    require((source == "common" && target == "common" && games.size == 1) ||
        (persistentProfileId.matches(source) && current.profiles.singleOrNull { it.id == target } != null)) {
        "Elige una cuenta local registrada. Los datos compartidos solo se restauran en common."
    }
    val groups = entries.groupBy { it.game to it.profile }
    val plans = games.flatMap { game ->
        require(saveTitleId.matches(game.id) && game.profiles.any { it.id == source }) {
            "El perfil de origen no pertenece a ${game.name}."
        }
        val selections = mutableListOf(source to target)
        if (includeCommon && source != "common" && game.profiles.any { it.id == "common" })
            selections += "common" to "common"
        val previous = expected.titles.singleOrNull { it.id == game.id }?.saves.orEmpty()
        val actual = current.titles.singleOrNull { it.id == game.id }?.saves.orEmpty()
        selections.map { (from, to) ->
            check((to in previous) == (to in actual)) { "Cambió la partida de destino. Actualiza y confirma de nuevo." }
            val items = groups[game.id to from]
            check(!items.isNullOrEmpty() && items.any { !it.directory }) { "Faltan archivos de ${game.name} · $from." }
            Triple(game.id, to, items)
        }
    }
    val usr = checkNotNull(root.child("usr"))
    val created = mutableListOf<CemuEntry>()
    try {
        val destinations = plans.map { (id, to, items) ->
            val user = listOf("save","00050000",id.takeLast(8),"user").fold(usr) { folder, segment ->
                (folder.child(segment) ?: folder.create(segment, true).also(created::add)).also {
                    check(it.directory && it.name.equals(segment, true))
                }
            }
            SaveDestination(user, to, items)
        }
        return installSaves(destinations)
    } catch (failure: Exception) {
        for (dir in created.asReversed()) runCatching { if (dir.children().isEmpty()) dir.delete() }
        throw failure
    }
}
