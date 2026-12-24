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

    private fun selectedProfileEntries(zip: ZipFile, profileId: String?): Pair<String,List<Pair<MatchResult,ZipEntry>>>? {
        require(zip.size() <= 8192)
        val all=zip.entries().asSequence().filterNot { it.isDirectory }
            .mapNotNull { e -> actPathRegex.matchEntire(normalizedEntry(e.name))?.let { it to e } }.toList()
        val ids=all.filter { it.first.groupValues[2].equals("account.dat",true) && it.second.size>0 }
            .map { it.first.groupValues[1].lowercase() }.distinct()
        val id=if(profileId==null) ids.singleOrNull() ?: return null else ids.singleOrNull { it==profileId } ?: return null
        val entries=all.filter { it.first.groupValues[1].equals(id,true) }
        if(entries.count { it.first.groupValues[2].equals("account.dat",true) }!=1)return null
        return id to entries
    }

    /** A portrait must belong to the selected account, not another ZIP entry. Prefer the largest
     * valid original image for UI. The 32 pixel marker remains only for legacy Drive metadata. */
    private fun profileRaster(zip:ZipFile, profileId:String?): Pair<String,MiiRaster>? {
        val (id,entries)=selectedProfileEntries(zip,profileId) ?: return null
        val raster=listOf("miiimg00.dat","miiimg00.png").mapNotNull { filename ->
            val entry=entries.filter { it.first.groupValues[2].equals(filename,true) }.singleOrNull()?.second
                ?: return@mapNotNull null
            runCatching { decodeMiiRaster(readEntry(zip,entry,MII_SOURCE_MAX_BYTES.toLong())) }.getOrNull()
        }.maxByOrNull { it.width*it.height } ?: return null
        return id to raster
    }
    internal fun avatarFromZip(zip:ZipFile):DriveMiiAvatar? {
        val (id,raster)=profileRaster(zip,null)?:return null
        return driveMiiFromRaw(id, miiThumbnail(raster))?.let { driveMiiWithRaster(it,raster) }
    }

    internal fun localProfileFromZip(zip:ZipFile,sourceId:String): OfflineMiiSource {
        val (id,entries)=selectedProfileEntries(zip,sourceId) ?: error(tr("account_direct_invalid"))
        val record=entries.single { it.first.groupValues[2].equals("account.dat",true) }.second
        // Only extract the two public appearance fields. Never install the console's account.dat,
        // transferable identifier, principal, UUID, cached password, certificates or keys.
        val public=parseOfflineMii(readEntry(zip,record,65536),id) ?: error(tr("account_direct_invalid"))
        return public.copy(raster=profileRaster(zip,id)?.second)
    }

    internal suspend fun localProfile(backupId:String,sourceId:String):OfflineMiiSource {
        val backup=ReceivedBackups.list().singleOrNull { it.id==backupId } ?: error(tr("core_account_zip_missing"))
        check(backup.games.isEmpty() && backup.issue==null) { tr("account_direct_invalid") }
        return ZipFile(ReceivedBackups.archiveFile(backupId)).use { localProfileFromZip(it,sourceId) }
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

    private data class AccountCacheKey(val backup:ReceivedBackup,val length:Long,val modified:Long)
    private val summaries=object:LinkedHashMap<AccountCacheKey,AccountBackupSummary>(16,0.75f,true) {
        override fun removeEldestEntry(eldest:MutableMap.MutableEntry<AccountCacheKey,AccountBackupSummary>?)=size>24
    }

    internal fun profilePortraitsFromZip(zip:ZipFile,profileIds:Collection<String>):Map<String,ByteArray> {
        // Exact per-ID raster only. Bound work and memory for large archives.
        var totalBytes=0
        val portraits=linkedMapOf<String,ByteArray>()
        for(id in profileIds.distinct().take(16)) {
            val bytes=runCatching { profileRaster(zip,id)?.second?.let(::miiRasterPng) }.getOrNull()
            if(bytes!=null && totalBytes+bytes.size<=768*1024) {
                portraits[id]=bytes;totalBytes+=bytes.size
            }
        }
        return portraits
    }
    // Legacy archives are indexed by entry name. Only the public manifest and Mii thumbnail are decoded.
    private fun summary(backup: ReceivedBackup): AccountBackupSummary? {
        val archive = ReceivedBackups.archiveFile(backup.id)
        if (!archive.isFile || backup.games.isNotEmpty()) return null
        val key=AccountCacheKey(backup,archive.length(),archive.lastModified())
        synchronized(summaries) { summaries[key] }?.let { return it }
        var manifestText: String? = null
        var avatar: ByteArray? = null
        val portraits=linkedMapOf<String,ByteArray>()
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
            portraits.putAll(profilePortraitsFromZip(zip,discoveredProfiles.keys))
            avatar=discoveredProfiles.keys.singleOrNull()?.let(portraits::get)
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

        val profiles = discoveredProfiles.map { (id, name) -> AccountProfileInfo(id,name,portraits[id]) }
        val title = backup.name.removeSuffix(".zip")
        return AccountBackupSummary(backup.id, title, backup.source, backup.receivedAt,
            network, profiles, hasOtp, hasSeeprom, hasCerts, emptyList(), profiles.firstOrNull()?.name ?: title, avatar).also {
            synchronized(summaries) { summaries[key]=it }
        }
    }

    internal suspend fun publicAppearance(backupId: String, sourceId: String): LocalProfileAppearance.Public {
        val backup = ReceivedBackups.list().singleOrNull { it.id == backupId } ?: error(tr("core_account_zip_missing"))
        val visible = summary(backup)?.profiles?.singleOrNull { it.id == sourceId } ?: error(tr("profile_target_unavailable"))
        val png = ZipFile(ReceivedBackups.archiveFile(backupId)).use { zip -> profileRaster(zip,sourceId)?.second?.let(::miiRasterPng) }
        return LocalProfileAppearance.Public(visible.name,png)
    }

    /** Keep original only upon the user's explicit opt-in. Offline copies preserve safe public
     * appearance and recognized game saves; they never contain the original ACT record or keys. */
    actual suspend fun prepareExport(bytes: ByteArray, includeOnline: Boolean):ByteArray = withContext(Dispatchers.IO) {
        check(isTransferAccountZip(bytes)) { tr("core_account_zip_missing") }
        if(includeOnline) return@withContext bytes
        val tmp=java.nio.file.Files.createTempFile("cream-account-scope-", ".zip").toFile()
        try {
            tmp.writeBytes(bytes)
            ZipFile(tmp).use { zip ->
                require(zip.size()<=8192)
                val profiles=zip.entries().asSequence().filterNot { it.isDirectory }.mapNotNull { entry ->
                    actPathRegex.matchEntire(normalizedEntry(entry.name))?.takeIf { it.groupValues[2].equals("account.dat",true) }?.groupValues?.get(1)?.lowercase()
                }.toList()
                check(profiles.isNotEmpty() && profiles.distinct().size==profiles.size) { tr("drive5_offline_invalid") }
                val out=ByteArrayOutputStream()
                var total=0L
                val written=mutableSetOf<String>()
                java.util.zip.ZipOutputStream(out).use { dest ->
                    fun write(name:String, data:ByteArray) {
                        require(written.add(name) && !name.startsWith("/") && name.split('/').none { it==".." || it=="." || it.isEmpty() })
                        total+=data.size
                        require(total<=MAX_DRIVE_FILE_BYTES)
                        dest.putNextEntry(ZipEntry(name));dest.write(data);dest.closeEntry()
                    }
                    val labels=mutableListOf<Map<String,String>>()
                    for(id in profiles) {
                        val (profile,entries)=checkNotNull(selectedProfileEntries(zip,id))
                        val record=entries.single { it.first.groupValues[2].equals("account.dat",true) }.second
                        val public=parseOfflineMii(readEntry(zip,record,65536),profile)
                            ?: error(tr("drive5_offline_invalid"))
                        val base="mlc01/usr/save/system/act/$profile/"
                        write(base+"account.dat",offlineAccountRecord(profile,public))
                        profileRaster(zip,profile)?.second?.let { write(base+"miiimg00.dat",miiRasterTga(it)) }
                        labels+=mapOf("id" to profile,"name" to public.name)
                    }
                    // Save archives can contain legitimate user data but not arbitrary system paths.
                    // Only accept the game's existing interoperable save-tree paths, or the canonical Wii U user-save prefix.
                    val canonical=Regex("mlc01/usr/save/[0-9a-fA-F]{8}/[0-9a-fA-F]{8}/user/(?:common|[0-9a-fA-F]{8})/.+")
                    for(entry in zip.entries().asSequence().filterNot { it.isDirectory }) {
                        val name=normalizedEntry(entry.name)
                        if(com.cremacloud.testtransfer.LanSaveTree.savePath.matches(name) || canonical.matches(name)) {
                            require(name.length<=1024 && name.split('/').none { it.isEmpty() || it=="." || it==".." || it.any(Char::isISOControl) })
                            write(name,readEntry(zip,entry,MAX_DRIVE_FILE_BYTES.toLong()-total))
                        }
                    }
                    write("creamcloud-account.json",JsonCodec.stringify(jsonObjectOf("type" to "wiiu-account","online" to false,"accounts" to labels)).encodeToByteArray())
                }
                out.toByteArray().also { require(it.size<=MAX_DRIVE_FILE_BYTES) }
            }
        } finally { tmp.delete() }
    }

    actual suspend fun importArchive(name: String, bytes: ByteArray): ReceivedBackup = withContext(Dispatchers.IO) {
        ReceivedBackups.receiveAccount(name, bytes, tr("account_zip_local_source"), tr("account_zip_imported"))
    }

    actual suspend fun list(): List<AccountBackupSummary> = withContext(Dispatchers.IO) {
        val backups=ReceivedBackups.list()
        val ids=backups.mapTo(hashSetOf()) { it.id }
        synchronized(summaries) { summaries.keys.removeAll { it.backup.id !in ids } }
        backups.mapNotNull { runCatching { summary(it) }.getOrNull() }
    }
}
