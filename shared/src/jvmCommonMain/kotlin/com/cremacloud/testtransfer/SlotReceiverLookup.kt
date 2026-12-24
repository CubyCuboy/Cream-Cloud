package com.cremacloud.testtransfer

import com.cremacloud.network.NetworkHelpers
import java.io.File
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.util.Locale
import java.util.Properties
import java.util.zip.ZipFile

/** Read-only advisory lookup. We never expose archive contents, profile IDs,
 * names, file paths or other peers' records, and never authorize a replacement. */
internal object SlotReceiverLookup {
    private val digestPattern=Regex("[0-9a-f]{64}")
    private val profilePattern=Regex("[0-9a-f]{8}")
    private val titlePattern=Regex("[0-9a-f]{16}")
    private val accountEntry=Regex("(?:.*/)?mlc01/usr/save/system/act/([0-9a-fA-F]{8})/account\\.dat")
    private const val MaxScan=64
    internal data class Outcome(val matches:Int,val partial:Boolean)
    internal fun key(kind:Char,title:String,online:Boolean,profiles:List<String>):String?{
        val ids=profiles.map { if(it=="common")"00000000" else it.lowercase(Locale.ROOT) }.distinct().sorted()
        val game=if(kind=='G')title.lowercase(Locale.ROOT) else "0000000000000000"
        if(kind !in listOf('G','A')||!titlePattern.matches(game)||kind=='G'&&game.all{it=='0'}||
            ids.isEmpty()||ids.size>128||ids.any{!profilePattern.matches(it)||kind=='A'&&it=="00000000"})return null
        val text="CC_SLOT_V1|$kind|$game|${if(kind=='A'&&online)1 else 0}|${ids.joinToString(",")}"
        return NetworkHelpers.sha256Hex(text.toByteArray(StandardCharsets.UTF_8))
    }
    private fun regular(file:File)=file.isFile&&!Files.isSymbolicLink(file.toPath())
    private fun directory(file:File)=file.isDirectory&&!Files.isSymbolicLink(file.toPath())
    private fun accountKey(archive:File):String? {
        if(!regular(archive)||archive.length() !in 22L..128L*1024*1024)return null
        ZipFile(archive).use { z ->
            if(z.size() !in 1..8192)return null
            val names=z.entries().asSequence().filterNot{it.isDirectory}.map{it.name}.toList()
            if("creamcloud-account.json" !in names||
                names.any{it.startsWith("/")||it.contains("../")||it.contains('\\')})return null
            val profiles=names.mapNotNull{accountEntry.matchEntire(it)?.groupValues?.get(1)}
            val otp=names.any{it.substringAfterLast('/')=="otp.bin"}
            val seeprom=names.any{it.substringAfterLast('/')=="seeprom.bin"}
            if(otp!=seeprom)return null
            return key('A',"",otp,profiles)
        }
    }
    private fun receiptKey(dir:File,category:String):String?{
        if(!directory(dir))return null
        val meta=File(dir,"receipt.properties")
        if(!regular(meta)||meta.length() !in 1L..262144L)return null
        if(category==ACCOUNTS_FOLDER)return accountKey(File(dir,"backup.zip"))
        val info=Properties().apply{meta.inputStream().use(::load)}
        if(info.getProperty("issue")!=null||info.getProperty("games")!="1")return null
        val title=info.getProperty("0.id")?:return null
        val count=info.getProperty("0.profiles")?.toIntOrNull()?.takeIf{it in 1..128}?:return null
        val ids=(0 until count).map{info.getProperty("0.$it.id")?:return null}
        // A removed receipt must not be presented as an existing slot.
        val files=File(dir,"files")
        if(!directory(files)&&!regular(File(dir,"backup.zip")))return null
        if(directory(files)&&files.listFiles().isNullOrEmpty())return null
        return key('G',title,false,ids)
    }
    internal fun query(root:File, records:List<TransferredFileRecord>,sender:String,ip:String,type:String,scope:String):Outcome {
        if(!digestPattern.matches(scope)||sender.isBlank()||type.isBlank()||ip.isBlank())return Outcome(0,true)
        val candidates=records.asSequence().filter{
            it.sha256Valid&&it.direction==TransferDirection.RECEIVED_FROM_CLIENT&&it.peerName=="$sender ($ip)"&&
                it.peerDeviceName==sender&&it.peerDeviceType==type&&it.transport==PeerTransport.LAN&&
                (it.storageCategory==SAVES_FOLDER||it.storageCategory==ACCOUNTS_FOLDER)&&digestPattern.matches(it.id)
        }.distinctBy{it.id}.take(MaxScan+1).toList()
        // Historical legacy receipts may lack an attributable peer recording.
        // Only report checks as complete when an attributable list exists.
        var partial=candidates.size>MaxScan||candidates.isEmpty()
        var matches=0
        if(!directory(root))return Outcome(0,true)
        val canonical=root.canonicalFile
        for(record in candidates.take(MaxScan)){
            val dir=File(canonical,record.id)
            if(!dir.exists())continue
            val hash=runCatching {
                if(dir.canonicalFile.parentFile!=canonical)return@runCatching null
                receiptKey(dir,record.storageCategory!!)
            }.getOrNull()
            if(hash==null)partial=true else if(hash==scope)matches++
        }
        return Outcome(matches,partial)
    }
}
