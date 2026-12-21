package com.cremacloud.testtransfer

import com.cremacloud.core.LAN_SAVE_TREE_MIME
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.DataOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.util.Locale
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

internal object LanSaveTree {
    const val MIME = LAN_SAVE_TREE_MIME
    const val MAX_BYTES = 64 * 1024 * 1024
    const val MAX_ENTRIES = 8192
    val savePath = Regex("([^/]+)/([^/]+)/mlc01/usr/save/([0-9a-fA-F]{8})/([0-9a-fA-F]{8})/user/(common|[0-9a-fA-F]{8})(?:/.*)?")
    private val magic = "CCSAVE1\n".encodeToByteArray()
    private val reserved = Regex("(?i)(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\..*)?")

    class Entry(val path: String, val directory: Boolean, val bytes: ByteArray, val offset: Int, val size: Int)

    internal fun validPath(path: String): Boolean = path.length in 1..1023 && path.split('/').all { part ->
        part.isNotEmpty() && part != "." && part != ".." && part.length <= 255 &&
            !part.endsWith('.') && !part.endsWith(' ') && !reserved.matches(part) &&
            part.none { it.isISOControl() || it in "\\\":*?<>|" }
    }

    fun decode(bytes: ByteArray): List<Entry> {
        require(bytes.size in (magic.size + 1)..MAX_BYTES && bytes.copyOfRange(0, magic.size).contentEquals(magic)) {
            "Formato de carpeta LAN no válido."
        }
        val input = ByteBuffer.wrap(bytes)
        input.position(magic.size)
        val entries = arrayListOf<Entry>()
        val names = hashSetOf<String>()
        while (input.hasRemaining()) {
            val type = input.get().toInt()
            if (type == 0) {
                require(!input.hasRemaining() && entries.isNotEmpty()) { "Contenido sobrante o respaldo vacío." }
                val files = entries.filterNot { it.directory }.mapTo(hashSetOf()) { it.path.lowercase(Locale.ROOT) }
                require(files.isNotEmpty()) { "El respaldo no contiene archivos de guardado." }
                require(entries.none { entry ->
                    generateSequence(entry.path.substringBeforeLast('/', "")) { it.substringBeforeLast('/', "") }
                        .takeWhile { it.isNotEmpty() }.any { it.lowercase(Locale.ROOT) in files }
                }) { "Un archivo ocupa la ruta de una carpeta." }
                return entries
            }
            require((type == 1 || type == 2) && input.remaining() >= 6 && entries.size < MAX_ENTRIES)
            val nameBytes = input.short.toInt() and 0xffff
            val length = input.int
            require(nameBytes in 1..1023 && length >= 0 && length.toLong() + nameBytes <= input.remaining() &&
                (type != 1 || length == 0)) { "Entrada de respaldo incompleta." }
            val start = input.position()
            val name = bytes.decodeToString(start, start + nameBytes, throwOnInvalidSequence = true)
            require(validPath(name) && savePath.matches(name) && names.add(name.lowercase(Locale.ROOT))) {
                "Ruta de guardado no válida o repetida."
            }
            val offset = start + nameBytes
            entries.add(Entry(name, type == 1, bytes, offset, length))
            input.position(offset + length)
        }
        error("Falta el final del respaldo.")
    }

    fun encode(entries: Iterable<Entry>): ByteArray {
        val bytes = ByteArrayOutputStream()
        DataOutputStream(bytes).use { out ->
            out.write(magic)
            var count = 0
            for (entry in entries) {
                val path = entry.path.encodeToByteArray()
                require(++count <= MAX_ENTRIES && path.size in 1..1023 && validPath(entry.path) && savePath.matches(entry.path) &&
                    bytes.size().toLong() + 7 + path.size + entry.size + 1 <= MAX_BYTES) {
                    "El respaldo supera 64 MiB o contiene una ruta no válida."
                }
                out.writeByte(if (entry.directory) 1 else 2)
                out.writeShort(path.size)
                out.writeInt(entry.size)
                out.write(path)
                out.write(entry.bytes, entry.offset, entry.size)
            }
            out.writeByte(0)
        }
        return bytes.toByteArray()
    }

    fun fromZip(bytes: ByteArray): ByteArray {
        if (bytes.size >= magic.size && bytes.copyOfRange(0, magic.size).contentEquals(magic))
            return bytes.also { decode(it) }
        val result = arrayListOf<Entry>()
        var count = 0
        var inflated = 0L
        val chunk = ByteArray(8192)
        ZipInputStream(ByteArrayInputStream(bytes)).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
                require(++count <= MAX_ENTRIES)
                val path = entry.name.trimEnd('/')
                require(validPath(path)) { "El ZIP importado contiene rutas no válidas." }
                val save = savePath.matches(path)
                require(save || entry.isDirectory) { "El ZIP contiene archivos ajenos al guardado." }
                val data = ByteArrayOutputStream()
                while (true) {
                    val n = zip.read(chunk)
                    if (n < 0) break
                    inflated += n
                    require(inflated <= MAX_BYTES) { "El respaldo supera los 64 MiB." }
                    data.write(chunk, 0, n)
                }
                if (save) result.add(Entry(path, entry.isDirectory, data.toByteArray(), 0, data.size()))
                zip.closeEntry()
            }
        }
        return encode(result).also { decode(it) }
    }

    fun forTransfer(file: PickedTestFile): PickedTestFile {
        if (file.mimeType == MIME) {
            val entries = decode(file.bytes)
            val name = saveName(file.filename, entries.first().path)
            return if (name == file.filename) file else PickedTestFile(name, MIME, file.bytes, file.sourceUri)
        }
        if (transferFolder(file.filename, file.bytes) != SAVES_FOLDER) return file
        val tree = fromZip(file.bytes)
        val name = file.filename.dropLast(4).trim().ifBlank { saveName("", decode(tree).first().path) }
        return PickedTestFile(name, MIME, tree, file.sourceUri)
    }

    private fun saveName(filename: String, path: String): String {
        val title = path.substringBefore('/').trim()
        return filename.trim().ifBlank { title.ifBlank { "Partida Wii U" } }
    }

    fun writeFolder(entries: List<Entry>, directory: File) {
        check(directory.mkdir())
        for (entry in entries) {
            val file = File(directory, entry.path)
            check(file.canonicalPath.startsWith(directory.canonicalPath + File.separator))
            if (entry.directory) check(file.isDirectory || file.mkdirs())
            else {
                check(file.parentFile?.let { it.isDirectory || it.mkdirs() } == true)
                check(file.createNewFile()) { "La carpeta contiene rutas repetidas." }
                file.outputStream().use { it.write(entry.bytes, entry.offset, entry.size) }
            }
        }
    }

    fun toLegacyZip(bytes: ByteArray): ByteArray {
        if (bytes.size < magic.size || !bytes.copyOfRange(0, magic.size).contentEquals(magic)) return bytes
        val buffer = ByteArrayOutputStream()
        ZipOutputStream(buffer).use { zip ->
            for (entry in decode(bytes)) {
                zip.putNextEntry(ZipEntry(if (entry.directory) "${entry.path}/" else entry.path))
                zip.write(entry.bytes, entry.offset, entry.size)
                zip.closeEntry()
            }
        }
        return buffer.toByteArray()
    }

    fun exportZip(directory: File): ByteArray {
        val buffer = ByteArrayOutputStream()
        ZipOutputStream(buffer).use { zip ->
            directory.walkTopDown().drop(1).forEach { file ->
                val path = file.relativeTo(directory).invariantSeparatorsPath
                if (!savePath.matches(path)) return@forEach
                zip.putNextEntry(ZipEntry(if (file.isDirectory) "$path/" else path))
                if (file.isFile) file.inputStream().use { it.copyTo(zip) }
                zip.closeEntry()
            }
        }
        return buffer.toByteArray()
    }
}
