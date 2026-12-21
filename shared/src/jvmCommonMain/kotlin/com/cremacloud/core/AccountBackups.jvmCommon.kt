package com.cremacloud.core

import com.cremacloud.testtransfer.zipContains
import java.io.ByteArrayOutputStream
import java.io.File
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.CRC32
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

internal expect fun onlineCacheRoot(): File?

internal actual object AccountBackups {
    private val actPathRegex = Regex("(?:.*/)?mlc01/usr/save/system/act/([0-9a-fA-F]{8})/(.+)", RegexOption.IGNORE_CASE)
    private val certPathRegex = Regex("(?:.*/)?mlc01/sys/title/0005001b/10054000/content/(.+)", RegexOption.IGNORE_CASE)
    private val otpRegex = Regex("(?:.*/)?otp\\.bin", RegexOption.IGNORE_CASE)
    private val seepromRegex = Regex("(?:.*/)?seeprom\\.bin", RegexOption.IGNORE_CASE)

    internal fun isAccountZip(bytes: ByteArray) = zipContains(bytes) { name ->
        name.equals("creamcloud-account.json", true) || actPathRegex.matches(normalizedEntry(name)) ||
            otpRegex.matches(name) || seepromRegex.matches(name)
    }

    // Earlier Wii U builds concatenated the profile ID and first child.
    private val legacyAct = Regex("""(.*mlc01/usr/save/system/act/[0-9a-f]{8})([^/].*)""", RegexOption.IGNORE_CASE)
    private val legacyCert = Regex("""(.*mlc01/sys/title/0005001b/10054000/content)([^/].*)""", RegexOption.IGNORE_CASE)
    private fun normalizedEntry(name: String): String {
        val path = name.replace('\\','/').trimStart('/').trimEnd('/')
        val legacy = legacyAct.matchEntire(path) ?: legacyCert.matchEntire(path)
        return if (legacy == null) path else legacy.groupValues[1] + "/" + legacy.groupValues[2]
    }

    private fun readEntry(zip: ZipFile, entry: ZipEntry, limit: Long): ByteArray {
        require(entry.size in 0L..limit)
        val out = ByteArrayOutputStream()
        val crc = CRC32()
        zip.getInputStream(entry).use { stream ->
            val buffer = ByteArray(16384)
            while (true) {
                val n = stream.read(buffer)
                if (n < 0) break
                require(out.size().toLong() + n <= entry.size)
                crc.update(buffer, 0, n)
                out.write(buffer, 0, n)
            }
        }
        check(out.size().toLong() == entry.size && crc.value == entry.crc) { "Respaldo de cuenta dañado." }
        return out.toByteArray()
    }

    // Legacy archives are indexed by entry name. Only the public manifest is decoded.
    private fun summary(backup: ReceivedBackup): AccountBackupSummary? {
        val archive = ReceivedBackups.archiveFile(backup.id)
        if (!archive.isFile || backup.games.isNotEmpty()) return null
        var manifestText: String? = null
        val discoveredProfiles = linkedMapOf<String, String>()
        var hasOtp = false
        var hasSeeprom = false
        var hasCerts = false
        ZipFile(archive).use { zip ->
            require(zip.size() <= 8192)
            for (entry in zip.entries().asSequence()) {
                if (entry.isDirectory) continue
                val name = normalizedEntry(entry.name)
                val match = actPathRegex.matchEntire(name)
                when {
                    name == "creamcloud-account.json" -> manifestText = readEntry(zip,entry,65536).decodeToString()
                    match != null -> {
                        val id = match.groupValues[1].lowercase()
                        discoveredProfiles[id] = "Perfil $id"
                    }
                    otpRegex.matches(name) -> hasOtp = true
                    seepromRegex.matches(name) -> hasSeeprom = true
                    certPathRegex.matches(name) -> hasCerts = true
                }
            }
        }
        var network = OnlineNetwork.BOTH
        manifestText?.let { json ->
            Regex(""""network"\s*:\s*"([^"]+)"""").find(json)?.groupValues?.get(1)?.let {
                network = OnlineNetwork.fromId(it)
            }
            Regex("""\{\s*"id"\s*:\s*"([0-9a-fA-F]{8})"\s*,\s*"name"\s*:\s*"([^"]*)"\s*}""").findAll(json).forEach { m ->
                val id = m.groupValues[1].lowercase()
                val name = m.groupValues[2].ifBlank { "Perfil $id" }
                discoveredProfiles[id] = name
            }
        }

        if (discoveredProfiles.isEmpty() && !hasOtp && !hasSeeprom && !hasCerts && manifestText == null) return null
        val profiles = discoveredProfiles.map { (id, name) -> AccountProfileInfo(id, name) }
        val title = backup.name.removeSuffix(".zip")
        return AccountBackupSummary(backup.id, title, backup.source, backup.receivedAt,
            network, profiles, hasOtp, hasSeeprom, hasCerts, emptyList(), profiles.firstOrNull()?.name ?: title)
    }

    actual suspend fun list(): List<AccountBackupSummary> = withContext(Dispatchers.IO) {
        ReceivedBackups.list().mapNotNull { runCatching { summary(it) }.getOrNull() }
    }
}
