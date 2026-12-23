package com.cremacloud.testtransfer

import com.cremacloud.core.AccountBackups
import java.nio.ByteBuffer
import java.nio.ByteOrder

internal const val MULTIMEDIA_FOLDER = "Multimedia"
internal const val ACCOUNTS_FOLDER = "Cuentas"
internal const val SAVES_FOLDER = "Saves"

private val saveEntry = Regex(
    "(?:[^/]+/)*mlc01/usr/save/[0-9a-f]{8}/[0-9a-f]{8}/user/(?:common|[0-9a-f]{8})/.+",
    RegexOption.IGNORE_CASE
)

internal fun transferFolder(filename: String, bytes: ByteArray): String =
    com.cremacloud.core.debugReportDay(filename, bytes)?.let { "Debug/$it" } ?: when {
        AccountBackups.isTransferAccountZip(bytes) -> ACCOUNTS_FOLDER
        filename.endsWith(".zip", true) && containsWiiUSave(bytes) -> SAVES_FOLDER
        else -> MULTIMEDIA_FOLDER
    }

// Read ZIP entry names from the central directory. Classification never inflates received content.
private fun containsWiiUSave(bytes: ByteArray) = zipContains(bytes, saveEntry::matches)

internal fun zipContains(bytes: ByteArray, matches: (String) -> Boolean): Boolean {
    if (bytes.size < 22 || bytes[0] != 0x50.toByte() || bytes[1] != 0x4b.toByte()) return false
    val reader = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    fun word(offset: Int) = reader.getShort(offset).toInt() and 0xffff
    val footer = (bytes.size - 22 downTo maxOf(0, bytes.size - 65_557)).firstOrNull {
        reader.getInt(it) == 0x06054b50 && word(it + 20) == bytes.size - it - 22
    } ?: return false
    if (word(footer + 4) != 0 || word(footer + 6) != 0 || word(footer + 8) != word(footer + 10)) return false
    var position = reader.getInt(footer + 16)
    val size = reader.getInt(footer + 12)
    if (position < 0 || size < 0 || position.toLong() + size != footer.toLong()) return false
    if (word(footer + 10) !in 1..8192) return false
    val names = HashSet<String>()
    var inflated = 0L
    var found = false
    repeat(word(footer + 10)) {
        if (position > footer - 46 || reader.getInt(position) != 0x02014b50) return false
        val length = word(position + 28)
        val next = position + 46L + length + word(position + 30) + word(position + 32)
        if (next > footer) return false
        if (length !in 1..1024 || word(position + 8) and 1 != 0) return false
        val name = bytes.decodeToString(position + 46, position + 46 + length)
        val path = name.removeSuffix("/")
        if (path.any { it.isISOControl() || it in "\\:" } ||
            path.split('/').any { it.isBlank() || it == "." || it == ".." } ||
            !names.add(path.lowercase(java.util.Locale.ROOT))) return false
        val unpacked = reader.getInt(position + 24).toLong() and 0xffffffffL
        inflated += unpacked
        if (inflated > 128L * 1024 * 1024 || word(position + 34) != 0) return false
        if (unpacked > 0 && !name.endsWith('/') && matches(name)) found = true
        position = next.toInt()
    }
    return found && position == footer
}

internal fun transferDirectories(root: java.io.File): List<java.io.File> =
    listOf(root, root.resolve(MULTIMEDIA_FOLDER), root.resolve(SAVES_FOLDER)) +
        root.resolve("Debug").listFiles().orEmpty().filter { it.isDirectory && it.name.matches(Regex("""\d{4}-\d{2}-\d{2}""")) }
