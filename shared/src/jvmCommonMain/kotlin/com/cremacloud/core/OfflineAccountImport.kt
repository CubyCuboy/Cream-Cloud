package com.cremacloud.core

import java.io.StringReader
import java.io.ByteArrayOutputStream
import java.security.MessageDigest
import java.util.UUID
import javax.xml.parsers.DocumentBuilderFactory
import javax.xml.transform.TransformerFactory
import javax.xml.transform.dom.DOMSource
import javax.xml.transform.stream.StreamResult
import org.w3c.dom.Document
import org.w3c.dom.Element
import org.xml.sax.InputSource

/**
 * Cemu-compatible local account creation. See Cemu's Cafe/Account/Account.cpp
 * (Account::Save, CheckValid and RefreshAccounts), and config/CemuConfig.cpp
 * (Account/PersistentId), also retained by the Android port and Fractal.
 * No archive account record, NNID, UUID, credentials, certificates, console
 * identifiers or keys are copied. Only Mii appearance is imported; the new
 * account receives independently generated local identifiers. Saves are separate.
 */
internal data class OfflineMiiSource(val name:String,val dataHex:String,val nameHex:String,
                                     val raster:MiiRaster?=null) {
    val portrait:ByteArray? get()=raster?.let(::miiRasterPng)
    fun fingerprint():String = sha256((dataHex+nameHex+":"+(raster?.width?:0)+"x"+(raster?.height?:0)).encodeToByteArray()+(raster?.rgba?:ByteArray(0)))
}

private fun publicFields(bytes:ByteArray, keys:Set<String>):Map<String,String>? {
    if(bytes.size !in 1..65536)return null
    val text=runCatching { bytes.decodeToString(throwOnInvalidSequence=true) }.getOrNull() ?: return null
    val lines=text.removePrefix("\uFEFF").lineSequence()
    if(lines.firstOrNull()?.trim()!="AccountInstance_20120705")return null
    val fields=linkedMapOf<String,String>()
    for(line in lines.drop(1)) {
        val separator=line.indexOf('=')
        if(separator<0)continue
        val key=line.substring(0,separator)
        if(key !in keys)continue
        if(fields.put(key,line.substring(separator+1).trim())!=null)return null
    }
    return fields
}
private fun decodedName(value:String?):String? {
    if(value==null || !value.matches(Regex("[0-9a-fA-F]{44}")))return null
    val name=value.chunked(4).map { it.toInt(16).toChar() }.joinToString("")
        .substringBefore('\u0000').trim()
    return name.takeIf { it.isNotEmpty() && it.none(Char::isISOControl) }
}
internal fun publicMiiName(bytes:ByteArray):String? =
    decodedName(publicFields(bytes,setOf("MiiName"))?.get("MiiName"))

internal fun parseOfflineMii(bytes:ByteArray, expectedId:String):OfflineMiiSource? {
    if(!persistentProfileId.matches(expectedId))return null
    val fields=publicFields(bytes,setOf("PersistentId","MiiName","MiiData"))?:return null
    if(!fields["PersistentId"].equals(expectedId,true))return null
    val nameHex=fields["MiiName"]?.lowercase()?:return null
    val name=decodedName(nameHex)?:return null
    val data=fields["MiiData"]?.lowercase()?:return null
    if(!data.matches(Regex("[0-9a-f]{192}")) || data.all { it=='0' })return null
    return OfflineMiiSource(name,data,nameHex)
}

internal fun offlineAccountRecord(id:String,source:OfflineMiiSource,uuid:UUID=UUID.randomUUID()):ByteArray {
    require(persistentProfileId.matches(id))
    val identity=uuid.toString().replace("-","")
    // Cemu generates an offline transferable base from its own UUID. Importantly,
    // neither it nor the UUID originates from the Wii U account being imported.
    return buildString {
        appendLine("AccountInstance_20120705")
        appendLine("PersistentId=$id")
        appendLine("TransferableIdBase=2000004"+identity.takeLast(8))
        appendLine("Uuid=$identity")
        appendLine("MiiData="+source.dataHex)
        appendLine("MiiName="+source.nameHex)
        appendLine("AccountId=")
        appendLine("PrincipalId=0")
        appendLine("EmailAddress=")
        appendLine("IsPasswordCacheEnabled=0")
    }.encodeToByteArray()
}

internal fun CemuEntry.accountRead(max:Int):ByteArray {
    check(!directory)
    return input().use { inStream ->
        val out=ByteArrayOutputStream(); val buf=ByteArray(8192)
        while(true) {
            val n=inStream.read(buf)
            if(n<0)break
            check(n>0 && out.size()+n<=max)
            out.write(buf,0,n)
        }
        out.toByteArray()
    }
}
private fun sha256(bytes:ByteArray)=MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

private fun nextLocalProfileId(root:CemuEntry):String {
    val act=root.path("usr","save","system","act")?.takeIf { it.directory }
        ?: error(tr("account_direct_no_act"))
    val entries=act.children()
    val used=entries.filter { persistentProfileId.matches(it.name) }.map { it.name.lowercase() }
    check(used.size<12) { tr("account_direct_slots") }
    // Never attach an old/orphaned save directory to a newly created account.
    val orphanIds=root.path("usr","save")?.children().orEmpty()
        .filter { it.directory && it.name.matches(Regex("[0-9a-fA-F]{8}")) }
        .flatMap { type -> type.children().filter { it.directory && it.name.matches(Regex("[0-9a-fA-F]{8}")) } }
        .flatMap { title -> title.child("user")?.children().orEmpty() }
        .filter { persistentProfileId.matches(it.name) }.map { it.name.lowercase() }
    val head=act.child("persisid.dat")?.let {
        val lines=it.accountRead(4096).decodeToString().lineSequence()
        val value=lines.filter { line -> line.startsWith("PersistentIdHead=") }.singleOrNull()
            ?.substringAfter('=')?.trim()?.toUIntOrNull(16)
        check(value!=null && value in 0x80000000u..0x8fffffffu) { tr("account_direct_invalid_manager") }
        value
    }?:0x80000000u
    val highest=(used+orphanIds).map { it.toUInt(16) }.maxOrNull()?.let { maxOf(it,head) }?:head
    check(highest<0x8fffffffu) { tr("account_direct_slots") }
    return (highest+1u).toString(16)
}

private const val settingsBound=8*1024*1024
private const val settingsFile="settings.xml"
private const val rollbackPrefix=".creamcloud-settings-rollback-"

private fun directElements(e:Element,name:String):List<Element> =
    (0 until e.childNodes.length).mapNotNull { e.childNodes.item(it) as? Element }.filter { it.tagName==name }

private data class ActiveSettingsDocument(val document:Document,val root:Element,val account:Element,val id:Element)
private fun activeSettingsXml(bytes:ByteArray):ActiveSettingsDocument? = runCatching {
    require(bytes.size in 1..settingsBound)
    val text=bytes.decodeToString(throwOnInvalidSequence=true)
    require('\u0000' !in text && !text.contains("<!DOCTYPE",true) && !text.contains("<!ENTITY",true))
    val factory=DocumentBuilderFactory.newInstance().apply {
        isExpandEntityReferences=false
        isNamespaceAware=false
    }
    // Parse the same strictly decoded UTF-8 characters we checked above.
    // Parsing the original bytes allowed a UTF-16 declaration to bypass the checks.
    // Reject external lookups even on providers without all Xerces-specific features.
    val builder=factory.newDocumentBuilder().apply {
        setEntityResolver { _, _ -> throw org.xml.sax.SAXException("External XML resolution disabled") }
    }
    val document=builder.parse(InputSource(StringReader(text.removePrefix("\uFEFF"))))
    val root=document.documentElement.takeIf { it.tagName=="content" }?:return null
    val account=directElements(root,"Account").singleOrNull()?:return null
    val id=directElements(account,"PersistentId").singleOrNull()?:return null
    require(id.childNodes.length==1 && id.textContent.trim().toUIntOrNull()!=null)
    ActiveSettingsDocument(document,root,account,id)
}.getOrNull()

internal fun primarySettingBytes(original:ByteArray,id:String):ByteArray {
    require(persistentProfileId.matches(id))
    val xml=activeSettingsXml(original)?:error(tr("account_direct_primary_unavailable"))
    val numeric=id.toUInt(16).toString()
    xml.id.textContent=numeric
    // A newly created profile is explicitly offline, even if older Cemu settings
    // had the legacy online switch enabled for other accounts.
    val services=directElements(xml.root,"AccountService")
    require(services.size<=1)
    val service=services.singleOrNull()?:xml.document.createElement("AccountService").also { xml.root.appendChild(it) }
    check(directElements(service,"SelectedService").none { it.getAttribute("PersistentId")==numeric })
    service.appendChild(xml.document.createElement("SelectedService").apply {
        setAttribute("PersistentId",numeric);setAttribute("Service","0")
    })
    val result=ByteArrayOutputStream().apply {
        TransformerFactory.newInstance().newTransformer().transform(DOMSource(xml.document),StreamResult(this))
    }.toByteArray()
    check(activeSettingsXml(result)?.id?.textContent==numeric)
    return result
}

private fun missingSettingsRecovery(base:CemuEntry?):CemuEntry? {
    if(base==null || base.child(settingsFile)!=null)return null
    val pending=base.children().filter { !it.directory && it.name.startsWith(rollbackPrefix) && it.name.endsWith(".xml") }
    if(pending.size!=1)return null
    return pending.single().takeIf { runCatching { activeSettingsXml(it.accountRead(settingsBound))!=null }.getOrDefault(false) }
}

internal fun recoverAccountSettings(base:CemuEntry):String {
    val copy=missingSettingsRecovery(base)?:error(tr("account_direct_no_recovery"))
    val before=copy.accountRead(settingsBound)
    check(base.child(settingsFile)==null)
    copy.rename(settingsFile)
    check(base.child(settingsFile)?.accountRead(settingsBound)?.contentEquals(before)==true)
    return base.location
}

internal fun prepareAccountImport(root:CemuEntry,base:CemuEntry?,install:CemuInstall,source:OfflineMiiSource,
                                  backupId:String,sourceId:String):CemuAccountImportPreview {
    val targetId=nextLocalProfileId(root)
    val settingsEntry=runCatching { base?.child(settingsFile) }.getOrNull()
    val settings=runCatching { settingsEntry?.accountRead(settingsBound) }.getOrNull()
    val primary=settings?.let { runCatching { primarySettingBytes(it,targetId);true }.getOrDefault(false) }?:false
    return CemuAccountImportPreview(install,backupId,sourceId,source.name,source.portrait,targetId,primary,
        missingSettingsRecovery(base)!=null,source.fingerprint(),settings?.let(::sha256),
        settingsEntry?.storageId?.takeIf { settings!=null })
}

/** File transaction with readback. Desktop replacement is atomic. SAF providers may require
 * two renames: the original is retained under a recognizable rollback name until verified.
 * If interrupted while settings.xml is absent, recoverAccountSettings restores it without
 * replacing any existing file. All transactions preserve existing account folders and saves. */
private class AccountSelectionTransaction(private val base:CemuEntry,private val before:ByteArray,private val next:ByteArray) {
    private val token=UUID.randomUUID().toString()
    private val stagedName=".creamcloud-settings-stage-$token.xml"
    private val rollbackName="$rollbackPrefix$token.xml"
    private val backupName=".creamcloud-settings-backup-$token.xml"

    fun prepare() {
        check(base.child(settingsFile)?.accountRead(settingsBound)?.contentEquals(before)==true)
        writeVerified(base,stagedName,next,settingsBound)
        // Always retain a verified byte-for-byte copy. Local replacement never leaves
        // settings.xml absent; generic SAF has a recovery name as an additional safeguard.
        writeVerified(base,backupName,before,settingsBound)
    }
    fun publish():String {
        check(base.child(settingsFile)?.accountRead(settingsBound)?.contentEquals(before)==true)
        val staged=checkNotNull(base.child(stagedName))
        if(base is LocalCemuEntry) {
            base.replaceStaged(stagedName,settingsFile)
        } else {
            checkNotNull(base.child(settingsFile)).rename(rollbackName)
            check(base.child(rollbackName)?.accountRead(settingsBound)?.contentEquals(before)==true)
            check(base.child(settingsFile)==null)
            staged.rename(settingsFile)
        }
        check(base.child(settingsFile)?.accountRead(settingsBound)?.contentEquals(next)==true)
        // The separately verified backup is retained after success; the SAF rollback
        // file is redundant but also retained if deletion is not supported.
        base.child(rollbackName)?.let { old ->
            if(old.accountRead(settingsBound).contentEquals(before))runCatching { old.delete() }
        }
        return "${base.location}/$backupName"
    }
    fun rollback() {
        val current=base.child(settingsFile)
        if(current!=null && current.accountRead(settingsBound).contentEquals(next)) {
            if(base is LocalCemuEntry) {
                val restore=".creamcloud-settings-restore-$token.xml"
                writeVerified(base,restore,before,settingsBound)
                base.replaceStaged(restore,settingsFile)
            } else {
                // Rename instead of delete to preserve the current data if recovery fails.
                current.rename(".creamcloud-settings-failed-$token.xml")
            }
        }
        if(base.child(settingsFile)==null) {
            val old=base.child(rollbackName)?:base.child(backupName)
            check(old?.accountRead(settingsBound)?.contentEquals(before)==true)
            checkNotNull(old).rename(settingsFile)
        }
        // Fail closed if an external process changed settings. Keep backups.
        check(base.child(settingsFile)?.accountRead(settingsBound)?.contentEquals(before)==true)
        base.child(stagedName)?.let { runCatching { it.delete() } }
    }
}

private fun writeVerified(dir:CemuEntry,name:String,bytes:ByteArray,bound:Int) {
    check(dir.child(name)==null)
    val file=dir.create(name,false)
    file.output().use { it.write(bytes) }
    check(dir.child(name)?.accountRead(bound)?.contentEquals(bytes)==true) { tr("core_staged_verify_failed") }
}

internal fun installOfflineAccount(root:CemuEntry,base:CemuEntry?,preview:CemuAccountImportPreview,
                                   source:OfflineMiiSource,makePrimary:Boolean):CemuAccountImportResult {
    check(root.storageId==preview.install.rootId && root.location==preview.install.location)
    val current=prepareAccountImport(root,base,preview.install,source,preview.backupId,preview.sourceId)
    check(preview.newProfileId==current.newProfileId && preview.sourceFingerprint==current.sourceFingerprint &&
        (!makePrimary || (preview.settingsFingerprint==current.settingsFingerprint &&
            preview.settingsStorageId==current.settingsStorageId))) { tr("account_direct_changed") }
    check(!makePrimary || current.canMakePrimary) { tr("account_direct_primary_unavailable") }
    val target=current.newProfileId
    val act=checkNotNull(root.path("usr","save","system","act"))
    val stageName=".creamcloud-account-"+UUID.randomUUID().toString()
    val record=offlineAccountRecord(target,source)
    val portrait=source.raster?.let(::miiRasterTga)
    val selection=if(makePrimary) {
        val folder=checkNotNull(base)
        val setting=checkNotNull(folder.child(settingsFile))
        check(setting.storageId==current.settingsStorageId) { tr("account_direct_changed") }
        val before=setting.accountRead(settingsBound)
        check(sha256(before)==current.settingsFingerprint)
        AccountSelectionTransaction(folder,before,primarySettingBytes(before,target))
    } else null
    var published=false
    var settingsStarted=false
    try {
        val stage=act.create(stageName,true)
        writeVerified(stage,"account.dat",record,65536)
        if(portrait!=null)writeVerified(stage,"miiimg00.dat",portrait,MII_SOURCE_MAX_BYTES)
        // Stage and re-read settings before publishing the new account.
        if(selection!=null) {
            settingsStarted=true
            selection.prepare()
        }
        check(nextLocalProfileId(root)==target && act.child(target)==null)
        stage.rename(target)
        published=true
        val account=checkNotNull(act.child(target))
        check(account.child("account.dat")?.accountRead(65536)?.contentEquals(record)==true)
        if(portrait!=null)check(account.child("miiimg00.dat")?.accountRead(MII_SOURCE_MAX_BYTES)?.contentEquals(portrait)==true)
        val backup=selection?.publish()
        return CemuAccountImportResult(target,makePrimary,backup)
    } catch(failure:Exception) {
        // Existing accounts/saves are never touched. Restore the selection first;
        // remove only the exact account we staged if the selection has recovered.
        val recovered=if(settingsStarted)runCatching { checkNotNull(selection).rollback() }.isSuccess else true
        if(recovered && published)runCatching {
            val account=checkNotNull(act.child(target))
            if(account.child("account.dat")?.accountRead(65536)?.contentEquals(record)==true &&
                account.children().all { it.name in setOf("account.dat","miiimg00.dat") })account.delete()
        }
        runCatching { act.child(stageName)?.delete() }
        if(!recovered)throw IllegalStateException(tr("account_direct_recovery_required",base?.location.orEmpty()),failure)
        throw failure
    }
}
