package com.cremacloud.core

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.DataInputStream
import java.io.DataOutputStream
import java.util.UUID
import java.util.zip.CRC32

/** Offline appearance attached to an already existing emulator profile. No archive
 * entries, native account records, platform credentials or system files are installed. */
internal object LocalProfileAppearance {
    data class Public(val label: String, val png: ByteArray?)
    private const val dir = "CreamCloud-Profiles"
    private const val limit = MII_SOURCE_MAX_BYTES + 2048
    private val profile = Regex("8[0-9a-f]{7}")
    private val magic = byteArrayOf(67, 67, 80, 49)
    private fun revisions(folder: CemuEntry, target: String) =
        folder.children().filter { !it.directory && it.name.matches(Regex(target+"-[0-9]{10}[.]ccprofile")) }
            .sortedByDescending { it.name }
    private fun data(e: CemuEntry): ByteArray = e.input().use { stream ->
        val out = ByteArrayOutputStream(); val buffer = ByteArray(2048)
        while (true) {
            val n = stream.read(buffer)
            if (n < 0) break
            require(n > 0 && out.size() + n <= limit)
            out.write(buffer, 0, n)
        }
        out.toByteArray()
    }
    /* Both legacy 32 px and original-size, bounded PNG appearances are supported. */
    private fun thumbnail(bytes:ByteArray):Boolean = bytes.isEmpty() ||
        (bytes.size in 33..MII_SOURCE_MAX_BYTES &&
            bytes.copyOfRange(0,8).contentEquals(byteArrayOf(-119,80,78,71,13,10,26,10)) &&
            bytes.copyOfRange(12,16).contentEquals("IHDR".encodeToByteArray()) &&
            decodeMiiRaster(bytes)!=null)
    private fun unpack(bytes: ByteArray): Public = DataInputStream(ByteArrayInputStream(bytes)).use { input ->
        require(bytes.size in 14..limit && magic.all { it == input.readByte() })
        val label = input.readUTF()
        require(label.length in 1..128 && label.none(Char::isISOControl))
        val n = input.readInt()
        require(n in 0..(limit-32) && n == input.available()-8)
        val image = ByteArray(n).also(input::readFully)
        require(input.readLong() == CRC32().apply { update(bytes, 0, bytes.size-8) }.value)
        require(thumbnail(image))
        Public(label, image.takeIf { it.isNotEmpty() })
    }
    fun read(root: CemuEntry, id: String): Public? {
        if(!id.matches(profile))return null
        val folder = root.child(dir)?.takeIf { it.directory } ?: return null
        return revisions(folder, id).take(2).firstNotNullOfOrNull { runCatching { unpack(data(it)) }.getOrNull() }
    }
    fun save(root: CemuEntry, target: String, public: Public) {
        require(target.matches(profile))
        val account = root.path("usr","save","system","act",target)
        require(account?.child("account.dat")?.directory == false) { tr("profile_target_unavailable") }
        require(public.label.length in 1..128 && public.label.none(Char::isISOControl))
        val image=public.png?:ByteArray(0)
        require(image.size <= limit-512 && thumbnail(image))
        val bytes=ByteArrayOutputStream().also { out -> DataOutputStream(out).apply {
            write(magic);writeUTF(public.label);writeInt(image.size);write(image)
            writeLong(CRC32().apply { update(out.toByteArray()) }.value)
        } }.toByteArray()
        val folder = root.child(dir) ?: root.create(dir,true)
        check(folder.directory)
        val saved=revisions(folder,target)
        val seq=(saved.firstOrNull()?.name?.substringAfter('-')?.substringBefore('.')?.toLongOrNull()?:0L)+1
        check(seq <= 9999999999L)
        val finalName=target+"-"+seq.toString().padStart(10,'0')+".ccprofile"
        val tempName=".tmp-"+UUID.randomUUID().toString()
        val tmp=folder.create(tempName,false)
        try {
            tmp.output().use { it.write(bytes) }
            check(data(tmp).contentEquals(bytes))
            tmp.rename(finalName)
            // Never remove a prior generation until publication verifies.
            check(data(checkNotNull(folder.child(finalName))).contentEquals(bytes))
            saved.drop(1).forEach { runCatching { it.delete() } }
        } finally { folder.child(tempName)?.let { runCatching { it.delete() } } }
    }
}
