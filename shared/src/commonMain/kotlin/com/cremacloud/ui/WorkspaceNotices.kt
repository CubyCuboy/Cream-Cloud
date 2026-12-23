package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import kotlinx.coroutines.flow.map

internal enum class WorkspaceNoticeActionKind { RECEIVED, INCOMING, OUTBOUND }
/** Identifiers refer to local transfer history or an authenticated peer's
 * outbox. A notice never persists an arbitrary opening path or executable. */
internal data class WorkspaceNoticeAction(
    val kind: WorkspaceNoticeActionKind, val id: String, val peer: String? = null
) {
    private val validId get() = id.length in 1..128 && id.all {
        it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' || it in "-_.:"
    }
    private val validPeer get() = peer?.let { value ->
        value.length in 1..256 && value.all {
            it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' || it in "-_.:/[]%"
        }
    } == true
    val valid: Boolean get() = validId && when (kind) {
        WorkspaceNoticeActionKind.RECEIVED -> peer == null
        WorkspaceNoticeActionKind.INCOMING,WorkspaceNoticeActionKind.OUTBOUND -> validPeer
    }
    val key: String get() = "action:" + kind.name + ":" +
        (peer?.let { it.length.toString() + ":" + it + ":" } ?: "") + id
}
internal data class WorkspaceNotice(
    val message: String, val read: Boolean, val deviceType: com.cremacloud.core.DeviceType? = null,
    val tone: NoticeTone = if (deviceType != null) NoticeTone.INFO else NoticeTone.ERROR,
    val action: WorkspaceNoticeAction? = null
) {
    val key: String get() = action?.takeIf { it.valid }?.key
        ?: "text:" + message
}
internal data class DisconnectedDevice(
    val id: Long, val name: String, val type: com.cremacloud.core.DeviceType?, val usb: Boolean, val intentional: Boolean
) {
    val transport: String get() = if (usb) "USB" else "LAN"
    val message: String get() = when {
        !intentional -> tr("ui_se_perdio_la_conexion_ffb27e4e") + transport + tr("ui_con_810451e7") + name + "."
        usb -> tr("ui_se_cerro_el_tunel_0bb0f416") + name + "."
        else -> tr("ui_se_cerro_la_conexion_7a8eaf63") + name + "."
    }
}

private val noticeKey = stringPreferencesKey("workspace_notices")
private fun decodeStructuredNotice(line: String): WorkspaceNotice? {
    val v3 = line.startsWith("v3|")
    val parts = line.split('|', limit = if (v3) 8 else 7)
    if (parts.size != (if (v3) 8 else 7) || parts[1] !in setOf("0", "1")) return null
    val tone = NoticeTone.entries.firstOrNull { it.name == parts[2] } ?: return null
    val device = com.cremacloud.core.DeviceType.entries.firstOrNull { it.wireValue == parts[3] }
    val kind = WorkspaceNoticeActionKind.entries.firstOrNull { it.name == parts[4] }
    val peer = if (v3) parts[6].takeIf { it.isNotEmpty() } else null
    val action = kind?.let { WorkspaceNoticeAction(it, parts[5], peer) }?.takeIf { it.valid }
    val message = parts.last().take(500)
    if (message.isBlank()) return null
    return WorkspaceNotice(message, parts[1] == "1", device, tone, action)
}
internal fun decodeWorkspaceNotices(value: String?) = value.orEmpty().lineSequence().mapNotNull { line ->
    if (line.startsWith("v2|") || line.startsWith("v3|")) decodeStructuredNotice(line)
    else if (line.length < 2 || line.first() !in charArrayOf('0', '1')) null else {
        val body = line.substring(1)
        val tone = body.takeIf { it.startsWith("[tone:") }?.substringAfter("[tone:")?.substringBefore(']')
            ?.let { tag -> NoticeTone.entries.firstOrNull { it.name == tag } }
        val raw = if (tone != null) body.substringAfter("] ") else body
        val meta = raw.takeIf { it.startsWith("[device:") }?.substringAfter("[device:")?.substringBefore(']')
        if (meta != null) WorkspaceNotice(raw.substringAfter("] "), line.first() == '1',
            com.cremacloud.core.DeviceType.entries.firstOrNull { it.wireValue == meta }, tone ?: NoticeTone.INFO)
        else WorkspaceNotice(raw, line.first() == '1', tone = tone ?: NoticeTone.ERROR)
    }
}.distinctBy { it.key }.take(80).toList()

internal fun encodeWorkspaceNotices(notices: List<WorkspaceNotice>) = notices.distinctBy { it.key }.take(80).joinToString("\n") {
    val action = it.action?.takeIf { action -> action.valid }
    listOf("v3", if (it.read) "1" else "0", it.tone.name, it.deviceType?.wireValue.orEmpty(),
        action?.kind?.name.orEmpty(), action?.id.orEmpty(), action?.peer.orEmpty(),
        it.message.replace(Regex("[\\r\\n]+"), " ").take(500)).joinToString("|")
}

internal val workspaceNotices get() = themeDataStore.data.map { prefs -> decodeWorkspaceNotices(prefs[noticeKey]).filterNot { isDiscoveryNoise(it.message) } }

internal suspend fun recordWorkspaceNotices(
    messages: List<String>, tone: NoticeTone = NoticeTone.ERROR, store: DataStore<Preferences> = themeDataStore,
    action: WorkspaceNoticeAction? = null
): String? {
    if (messages.isEmpty()) return null
    var newest: String? = null
    store.edit { prefs ->
        val previous = decodeWorkspaceNotices(prefs[noticeKey])
        val exactAction = action?.takeIf { messages.size == 1 && it.valid }
        val added = messages.map { it.replace(Regex("[\\r\\n]+"), " ").trim().take(500) }
            .filter { message -> message.isNotEmpty() && !isDiscoveryNoise(message) }
            .map { WorkspaceNotice(it, false, tone = tone, action = exactAction) }.distinctBy { it.key }
            .filter { notice -> previous.none { it.key == notice.key } }
        newest = added.firstOrNull()?.message
        if (added.isNotEmpty()) prefs[noticeKey] = encodeWorkspaceNotices((added + previous).take(80))

    }
    return newest
}

internal suspend fun markWorkspaceNoticeRead(message: String) {
    themeDataStore.edit { prefs ->
        prefs[noticeKey] = encodeWorkspaceNotices(decodeWorkspaceNotices(prefs[noticeKey]).map {
            if (it.message == message && !it.read) it.copy(read = true) else it
        })
    }
}

internal suspend fun markWorkspaceNoticeReadByKey(key: String, store: DataStore<Preferences> = themeDataStore) {
    store.edit { prefs ->
        prefs[noticeKey] = encodeWorkspaceNotices(decodeWorkspaceNotices(prefs[noticeKey]).map {
            if (it.key == key && !it.read) it.copy(read = true) else it
        })
    }
}

internal fun isDiscoveryNoise(message: String): Boolean {
    val text = message.trim().lowercase()
    // These are legacy persisted-message signatures, not user-visible literals.
    if (text.startsWith("conexión con equipo detectado:") || text.startsWith("connection to detected device:")) return false
    return text.startsWith("sin respuesta en ") || text.startsWith("no response at ") ||
        text.startsWith("error al buscar en lan") || text.startsWith("lan search error:") ||
        text.startsWith("selecciona un dispositivo lan") || text.startsWith("select a lan device") ||
        (text.contains("dispositivo") && (text.contains("no encontr") || text.contains("no se encontr") ||
            text.contains("no se logró conectar ningún") || text.contains("ningún dispositivo"))) ||
        text.startsWith("no other devices found") || text.startsWith("no devices found") ||
        text.startsWith("no new devices found")
}

internal suspend fun clearWorkspaceNotices(store: DataStore<Preferences> = themeDataStore): Boolean {
    var removed = false
    store.edit {
        removed = decodeWorkspaceNotices(it[noticeKey]).isNotEmpty()
        it.remove(noticeKey)
    }
    return removed
}

internal suspend fun deleteWorkspaceNotice(message: String, store: DataStore<Preferences> = themeDataStore): Boolean {
    var removed = false
    store.edit { prefs ->
        val current = decodeWorkspaceNotices(prefs[noticeKey])
        val remaining = current.filterNot { it.message == message }
        removed = remaining.size != current.size
        if (removed) prefs[noticeKey] = encodeWorkspaceNotices(remaining)
    }
    return removed
}

internal suspend fun deleteWorkspaceNoticeByKey(key: String, store: DataStore<Preferences> = themeDataStore): Boolean {
    var removed = false
    store.edit { prefs ->
        val current = decodeWorkspaceNotices(prefs[noticeKey])
        val remaining = current.filterNot { it.key == key }
        removed = remaining.size != current.size
        if (removed) prefs[noticeKey] = encodeWorkspaceNotices(remaining)
    }
    return removed
}

internal suspend fun recordDeviceDisconnect(event: DisconnectedDevice) {
    themeDataStore.edit { prefs ->
        val previous = decodeWorkspaceNotices(prefs[noticeKey]).filterNot { it.message == event.message }
        prefs[noticeKey] = encodeWorkspaceNotices((listOf(WorkspaceNotice(event.message, false, event.type, if (event.intentional) NoticeTone.INFO else NoticeTone.ERROR)) + previous).take(80))
    }
}

/** Only this receiver's known outcome changes its local inbox. Never import
 * read/delete state, free-form text or actions from another machine. */
internal suspend fun recordPeerFileFailure(action: WorkspaceNoticeAction, message:String, store:DataStore<Preferences> = themeDataStore){
    if(!action.valid || action.kind==WorkspaceNoticeActionKind.RECEIVED)return
    store.edit { prefs ->
        val list=decodeWorkspaceNotices(prefs[noticeKey])
        val row=WorkspaceNotice(message,false,tone=NoticeTone.ERROR,action=action)
        if(list.none{it.key==row.key&&it.tone==NoticeTone.ERROR&&it.message==message})
            prefs[noticeKey]=encodeWorkspaceNotices(listOf(row)+list.filterNot{it.key==action.key})
    }
}
internal fun keepCurrentOffers(list:List<WorkspaceNotice>,peer:String,active:Set<String>):List<WorkspaceNotice> =
    list.filterNot{row->row.action?.let{it.kind==WorkspaceNoticeActionKind.INCOMING && it.peer==peer && it.id !in active}==true}
internal suspend fun retireIncomingNotices(peer:String, active:Set<String>, store:DataStore<Preferences> = themeDataStore){
    store.edit { prefs ->
        val list=decodeWorkspaceNotices(prefs[noticeKey])
        val keep=keepCurrentOffers(list,peer,active)
        if(keep.size!=list.size)prefs[noticeKey]=encodeWorkspaceNotices(keep)
    }
}
