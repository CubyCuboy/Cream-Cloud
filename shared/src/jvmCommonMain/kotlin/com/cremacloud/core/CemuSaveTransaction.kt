package com.cremacloud.core

import com.cremacloud.testtransfer.LanSaveTree
import java.io.ByteArrayInputStream
import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest
import java.util.UUID

internal val persistentProfileId = Regex("8[0-9a-fA-F]{7}")
internal val saveTitleId = Regex("00050000[0-9a-fA-F]{8}")

// Keep the data source separate from the routing metadata. Profile switches only
// change the final folder. No account record or online material is a save.
internal data class SaveItem(val path: String, val open: (() -> InputStream)?) {
    val directory get() = open == null
    val match get() = checkNotNull(LanSaveTree.savePath.matchEntire(path))
    val game get() = match.groupValues.let { (it[3] + it[4]).lowercase() }
    val profile get() = match.groupValues[5].lowercase()
    init {
        require(LanSaveTree.validPath(path) && saveTitleId.matches(game) &&
            (profile == "common" || persistentProfileId.matches(profile))) { "Ruta de partida no válida." }
        val parts = path.split('/').drop(9)
        require((parts.isNotEmpty() || directory) && parts.size <= 32)
        parts.forEach(::checkSaveName)
    }
}

private fun checkSaveName(name: String) {
    require(name.isNotEmpty() && '/' !in name && LanSaveTree.validPath(name) &&
        name.lowercase() !in setOf("account.dat", "otp.bin", "seeprom.bin") &&
        !name.startsWith(".creamcloud-", true)) { "Nombre de archivo no admitido en una partida." }
}

internal fun LanSaveTree.Entry.saveItem() =
    SaveItem(path, if (directory) null else ({ ByteArrayInputStream(bytes, offset, size) }))

internal fun CemuEntry.saveChildren(): List<CemuEntry> {
    val children = children()
    val names = hashSetOf<String>()
    for (child in children) {
        checkSaveName(child.name)
        check(names.add(child.name.lowercase())) { "Hay nombres duplicados en $location." }
    }
    return children.sortedBy { it.name }
}

internal fun gatherProfile(
    user: CemuEntry, game: CemuTitle, profile: String, includeCommon: Boolean, label: String = "Perfil"
): List<SaveItem> {
    require(saveTitleId.matches(game.id) && (profile == "common" || persistentProfileId.matches(profile)))
    fun clean(text: String, fallback: String) = text.take(64)
        .replace(Regex("[^\\p{L}\\p{N} _-]"), "_").trim().takeIf { LanSaveTree.validPath(it) } ?: fallback
    val title = clean(game.name, game.id)
    val items = mutableListOf<SaveItem>()
    fun collect(dir: CemuEntry, path: String, depth: Int) {
        check(depth <= 32) { "Demasiados niveles de carpetas en $title." }
        for (child in dir.saveChildren()) {
            val name = "$path/${child.name}"
            items += SaveItem(name, if (child.directory) null else child::input)
            if (child.directory) collect(child, name, depth + 1)
        }
    }
    fun add(id: String, dir: CemuEntry) {
        val low = game.id.takeLast(8).lowercase()
        val alias = if (id == "common") "Datos compartidos" else clean(label.removeSuffix(" $id"), "Perfil")
        val prefix = "$title/$alias [$id]/mlc01/usr/save/00050000/$low/user/$id"
        val start = items.size
        collect(dir, prefix, 0)
        check(items.subList(start, items.size).any { !it.directory }) { "No hay archivos para $title · $id." }
    }
    add(profile, user.child(profile)?.takeIf { it.directory } ?: error("Falta la partida de $profile en $title."))
    if (includeCommon && profile != "common") user.child("common")?.takeIf { it.directory && it.children().isNotEmpty() }
        ?.let { add("common", it) }
    return items
}

// Digest while streaming. Verify the files reopened through the document
// provider, since a successful close alone does not guarantee the data survived.
internal fun InputStream.saveDigest(output: OutputStream? = null): String = use { input ->
    val hash = MessageDigest.getInstance("SHA-256")
    val bytes = ByteArray(32 * 1024)
    while (true) {
        val n = input.read(bytes)
        if (n == -1) break
        check(n > 0) { "Lectura de partida incompleta." }
        output?.write(bytes, 0, n)
        hash.update(bytes, 0, n)
    }
    hash.digest().joinToString("") { "%02x".format(it) }
}

private fun CemuEntry.snapshot(): Map<String, String> {
    val result = mutableMapOf<String, String>()
    fun visit(dir: CemuEntry, prefix: String, depth: Int) {
        check(depth <= 32)
        for (item in dir.saveChildren()) {
            val path = prefix + item.name
            result[path] = if (item.directory) "" else item.input().saveDigest()
            if (item.directory) visit(item, "$path/", depth + 1)
        }
    }
    visit(this, "", 0)
    return result
}

internal class SaveDestination(val user: CemuEntry, val target: String, val entries: List<SaveItem>) {
    init {
        require(target == "common" || persistentProfileId.matches(target))
        require(entries.any { !it.directory }) { "La partida de origen está vacía." }
        val first = entries.first()
        require((first.profile == "common") == (target == "common") &&
            entries.all { it.profile == first.profile && it.game == first.game }) { "Selección de perfil ambigua." }
        val names = mutableSetOf<String>()
        require(entries.all { names.add(it.path.split('/').drop(9).joinToString("/").lowercase()) }) {
            "Dos archivos ocupan la misma ruta del perfil."
        }
    }

    private val token = UUID.randomUUID()
    private val previousName = ".creamcloud-respaldo-$target-$token"
    private val stageName = ".creamcloud-preparando-$token"
    private val previous = user.child(target)?.also { check(it.directory) }
    private var stage: CemuEntry? = null
    private var before: Map<String, String>? = null
    private val expected = mutableMapOf<String, String>()
    private var published = false
    private var saved = false
    private var unchanged = false
    val backup: String? get() = if (saved) "${user.location}/$previousName" else null

    fun prepare() {
        before = previous?.snapshot()
        val staging = user.create(stageName, true)
        stage = staging
        for (entry in entries) {
            val parts = entry.path.split('/').drop(9)
            if (parts.isEmpty()) continue
            var path = ""
            val parent = (if (entry.directory) parts else parts.dropLast(1)).fold(staging) { dir, name ->
                path = if (path.isEmpty()) name else "$path/$name"
                expected[path] = ""
                (dir.child(name) ?: dir.create(name, true)).also { check(it.directory && it.name == name) }
            }
            if (!entry.directory) {
                check(parent.child(parts.last()) == null)
                expected[parts.joinToString("/")] = parent.create(parts.last(), false).output().use { out ->
                    checkNotNull(entry.open).invoke().saveDigest(out)
                }
            }
        }
        check(expected == staging.snapshot()) { "Falló la verificación de los archivos preparados." }
        unchanged = before == expected
        if (unchanged) {
            staging.delete()
            stage = null
        }
    }

    fun publish() {
        val current = user.child(target)
        check(current?.storageId == previous?.storageId && current?.snapshot() == before) {
            "El destino cambió. Cierra el emulador y vuelve a elegir la cuenta."
        }
        if (unchanged) return
        if (current != null) {
            current.rename(previousName)
            saved = true
            check(user.child(previousName)?.snapshot() == before) { "No se pudo verificar la copia anterior." }
        }
        check(user.child(target) == null)
        checkNotNull(stage).rename(target)
        published = true
        check(user.child(target)?.snapshot() == expected) { "El emulador no conservó la partida completa." }
    }

    fun rollback() {
        if (published) checkNotNull(user.child(target)).rename(stageName)
        if (saved) {
            checkNotNull(user.child(previousName)).rename(checkNotNull(previous).name)
            check(user.child(target)?.snapshot() == before)
        }
        if (stage != null) user.child(stageName)?.delete()
    }
}

internal fun installSaves(destinations: List<SaveDestination>): List<String> {
    require(destinations.isNotEmpty())
    require(destinations.distinctBy { it.user.storageId to it.target.lowercase() }.size == destinations.size)
    try {
        destinations.forEach { it.prepare() }
        destinations.forEach { it.publish() }
        return destinations.mapNotNull { it.backup }
    } catch (failure: Exception) {
        val pending = mutableListOf<String>()
        for (destination in destinations.asReversed()) {
            runCatching { destination.rollback() }.onFailure {
                pending += destination.backup ?: destination.user.location
                failure.addSuppressed(it)
            }
        }
        if (pending.isNotEmpty()) throw IllegalStateException(
            "Recuperación pendiente. Conserva las copias de ${pending.joinToString()}.", failure
        )
        throw failure
    }
}

internal fun installCemuProfile(user: CemuEntry, target: String, entries: List<LanSaveTree.Entry>): String? =
    installSaves(listOf(SaveDestination(user, target, entries.map { it.saveItem() }))).singleOrNull()
