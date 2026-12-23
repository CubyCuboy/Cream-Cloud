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

    // Profile identity comes from a real ACT record, never a ZIP filename, a manifest
    // name alone, or an unrelated system binary. Inspect the central directory only.
    internal fun isAccountZip(bytes: ByteArray) = isTransferAccountZip(bytes)
    internal fun isTransferAccountZip(bytes: ByteArray) = bytes.size in 22..MAX_DRIVE_FILE_BYTES &&
        zipContains(bytes) { name -> actPathRegex.matchEntire(normalizedEntry(name))
            ?.groupValues?.get(2)?.equals("account.dat", true) == true }

    // Earlier Wii U builds concatenated the profile ID and first child.
    private val legacyAct = Regex("""(.*mlc01/usr/save/system/act/[0-9a-f]{8})([^/].*)""", RegexOption.IGNORE_CASE)
    private val legacyCert = Regex("""(.*mlc01/sys/title/0005001b/10054000/content)([^/].*)""", RegexOption.IGNORE_CASE)
    actual suspend fun isAccountArchive(bytes: ByteArray): Boolean = withContext(Dispatchers.IO) {
        bytes.size in 1..MAX_DRIVE_FILE_BYTES && runCatching { isTransferAccountZip(bytes) }.getOrDefault(false)
    }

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
        check(out.size().toLong() == entry.size && crc.value == entry.crc) { tr("core_account_damaged") }
        return out.toByteArray()
    }

    /** An account thumbnail may only originate from miiimg00 of the matching
     * profile whose account.dat is actually present. Never inspect keys/certs. */
    internal fun avatarFromZip(zip: ZipFile): DriveMiiAvatar? = profileAvatar(zip,null)
    private fun profileAvatar(zip: ZipFile, profileId:String?): DriveMiiAvatar? {
        require(zip.size() <= 8192)
        val all=zip.entries().asSequence().filterNot { it.isDirectory }
            .mapNotNull { e -> actPathRegex.matchEntire(normalizedEntry(e.name))?.let { it to e } }.toList()
        val ids=all.filter { it.first.groupValues[2].equals("account.dat",true) }
            .map { it.first.groupValues[1].lowercase() }.distinct()
        // A multi-account package has no single unambiguous avatar.
        val id=if(profileId==null) ids.singleOrNull() ?: return null else ids.singleOrNull { it==profileId } ?: return null
        for(filename in listOf("miiimg00.dat","miiimg00.png")) {
            val entry=all.filter { it.first.groupValues[1].equals(id,true) &&
                it.first.groupValues[2].equals(filename,true) }.singleOrNull()?.second ?: continue
            val raw=runCatching { decodeMiiRaw(readEntry(zip,entry,262144)) }.getOrNull() ?: continue
            driveMiiFromRaw(id,raw)?.let { return it }
        }
        return null
    }

    internal fun avatarFromAccountBytes(bytes:ByteArray):DriveMiiAvatar? {
        if(bytes.size !in 1..MAX_DRIVE_FILE_BYTES)return null
        val file=java.nio.file.Files.createTempFile("cream-mii-thumbnail-", ".zip").toFile()
        return try {
            file.writeBytes(bytes)
            ZipFile(file).use(::avatarFromZip)
        } catch (_:Exception) { null }
        finally { file.delete() }
    }

    // Public metadata only. Bound nesting before handing an untrusted file to the
    // recursive JSON parser; malformed/older manifests fall back to the visible IDs.
    private fun parsePublicManifest(text: String): JsonValue.Obj? {
        var level=0
        var quoted=false
        var escaped=false
        for (c in text) {
            if (quoted) {
                if (escaped) escaped=false else if (c == '\\') escaped=true else if (c == '"') quoted=false
            } else when(c) {
                '"' -> quoted=true
                '{','[' -> if (++level > 12) return null
                '}',']' -> if (--level < 0) return null
            }
        }
        if (quoted || level != 0) return null
        return runCatching { JsonCodec.parseObject(text) }.getOrNull()?.takeIf {
            it.stringOrNull("type")?.equals("wiiu-account",true) == true
        }
    }

    // Legacy archives are indexed by entry name. Only the public manifest and Mii thumbnail are decoded.
    private fun summary(backup: ReceivedBackup): AccountBackupSummary? {
        val archive = ReceivedBackups.archiveFile(backup.id)
        if (!archive.isFile || backup.games.isNotEmpty()) return null
        var manifestText: String? = null
        var avatar: DriveMiiAvatar? = null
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
                    name.equals("creamcloud-account.json", true) -> manifestText = runCatching { readEntry(zip,entry,65536).decodeToString() }.getOrNull()
                    match != null && entry.size > 0 && match.groupValues[2].equals("account.dat", true) -> {
                        val id = match.groupValues[1].lowercase()
                        discoveredProfiles[id] = "Perfil $id"
                    }
                    otpRegex.matches(name) -> hasOtp = true
                    seepromRegex.matches(name) -> hasSeeprom = true
                    certPathRegex.matches(name) -> hasCerts = true
                }
            }
            avatar = runCatching { avatarFromZip(zip) }.getOrNull()
        }
        if (discoveredProfiles.isEmpty()) return null
        val manifest = manifestText?.let(::parsePublicManifest)
        val network = OnlineNetwork.fromId(manifest?.stringOrNull("network"))
        manifest?.arrayOrNull("accounts")?.items.orEmpty().forEach {
            val obj=it as? JsonValue.Obj ?: return@forEach
            val id=obj.stringOrNull("id")?.lowercase() ?: return@forEach
            val label=obj.stringOrNull("name")?.filterNot(Char::isISOControl)?.trim()?.take(128)
            if (id in discoveredProfiles && !label.isNullOrBlank()) discoveredProfiles[id]=label
        }

        val profiles = discoveredProfiles.map { (id, name) -> AccountProfileInfo(id, name) }
        val title = backup.name.removeSuffix(".zip")
        return AccountBackupSummary(backup.id, title, backup.source, backup.receivedAt,
            network, profiles, hasOtp, hasSeeprom, hasCerts, emptyList(), profiles.firstOrNull()?.name ?: title, avatar?.let(::driveMiiPng))
    }

    internal suspend fun publicAppearance(backupId: String, sourceId: String): LocalProfileAppearance.Public {
        val backup = ReceivedBackups.list().singleOrNull { it.id == backupId } ?: error(tr("core_account_zip_missing"))
        val visible = summary(backup)?.profiles?.singleOrNull { it.id == sourceId } ?: error(tr("profile_target_unavailable"))
        val png = ZipFile(ReceivedBackups.archiveFile(backupId)).use { zip -> profileAvatar(zip,sourceId)?.let(::driveMiiPng) }
        return LocalProfileAppearance.Public(visible.name,png)
    }

    actual suspend fun importArchive(name: String, bytes: ByteArray): ReceivedBackup = withContext(Dispatchers.IO) {
        ReceivedBackups.receiveAccount(name, bytes, tr("account_zip_local_source"), tr("account_zip_imported"))
    }

    actual suspend fun list(): List<AccountBackupSummary> = withContext(Dispatchers.IO) {
        ReceivedBackups.list().mapNotNull { runCatching { summary(it) }.getOrNull() }
    }
}
