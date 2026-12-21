package com.cremacloud.ui

import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import kotlinx.coroutines.flow.map

internal data class WorkspaceNotice(
    val message: String, val read: Boolean, val deviceType: com.cremacloud.core.DeviceType? = null,
    val tone: NoticeTone = if (deviceType != null) NoticeTone.INFO else NoticeTone.ERROR
)
internal data class DisconnectedDevice(
    val id: Long, val name: String, val type: com.cremacloud.core.DeviceType?, val usb: Boolean, val intentional: Boolean
) {
    val transport: String get() = if (usb) "USB" else "LAN"
    val message: String get() = when {
        !intentional -> "Se perdió la conexión " + transport + " con " + name + "."
        usb -> "Se cerró el túnel USB con " + name + "."
        else -> "Se cerró la conexión LAN con " + name + "."
    }
}

private val noticeKey = stringPreferencesKey("workspace_notices")
internal fun decodeWorkspaceNotices(value: String?) = value.orEmpty().lineSequence().mapNotNull { line ->
    if (line.length < 2) null else {
        val body = line.substring(1)
        val tone = body.takeIf { it.startsWith("[tone:") }?.substringAfter("[tone:")?.substringBefore(']')
            ?.let { tag -> NoticeTone.entries.firstOrNull { it.name == tag } }
        val raw = if (tone != null) body.substringAfter("] ") else body
        val meta = raw.takeIf { it.startsWith("[device:") }?.substringAfter("[device:")?.substringBefore(']')
        if (meta != null) WorkspaceNotice(raw.substringAfter("] "), line.first() == '1',
            com.cremacloud.core.DeviceType.entries.firstOrNull { it.wireValue == meta }, tone ?: NoticeTone.INFO)
        else WorkspaceNotice(raw, line.first() == '1', tone = tone ?: NoticeTone.ERROR)
    }
}.toList()

internal fun encodeWorkspaceNotices(notices: List<WorkspaceNotice>) = notices.joinToString("\n") {
    (if (it.read) "1" else "0") + "[tone:${it.tone.name}] " + (it.deviceType?.let { "[device:" + it.wireValue + "] " } ?: "") + it.message
}

internal val workspaceNotices get() = themeDataStore.data.map { prefs -> decodeWorkspaceNotices(prefs[noticeKey]).filterNot { isDiscoveryNoise(it.message) } }

internal suspend fun recordWorkspaceNotices(
    messages: List<String>, tone: NoticeTone = NoticeTone.ERROR, store: DataStore<Preferences> = themeDataStore
): String? {
    if (messages.isEmpty()) return null
    var newest: String? = null
    store.edit { prefs ->
        val previous = decodeWorkspaceNotices(prefs[noticeKey])
        val added = messages.map { it.replace(Regex("[\\r\\n]+"), " ").trim().take(500) }
            .distinct().filter { message -> message.isNotEmpty() && !isDiscoveryNoise(message) && previous.none { it.message == message } }
        newest = added.firstOrNull()
        if (added.isNotEmpty()) prefs[noticeKey] = encodeWorkspaceNotices(
            (added.map { WorkspaceNotice(it, false, tone = tone) } + previous).take(80)
        )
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

internal fun isDiscoveryNoise(message: String): Boolean {
    val text = message.trim().lowercase()
    if (text.startsWith("conexión con equipo detectado:")) return false
    return text.startsWith("sin respuesta en ") ||
        text.startsWith("error al buscar en lan") ||
        text.startsWith("selecciona un dispositivo lan") ||
        (text.contains("dispositivo") && (text.contains("no encontr") || text.contains("no se encontr") ||
            text.contains("no se logró conectar ningún") || text.contains("ningún dispositivo")))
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

internal suspend fun recordDeviceDisconnect(event: DisconnectedDevice) {
    themeDataStore.edit { prefs ->
        val previous = decodeWorkspaceNotices(prefs[noticeKey]).filterNot { it.message == event.message }
        prefs[noticeKey] = encodeWorkspaceNotices((listOf(WorkspaceNotice(event.message, false, event.type, if (event.intentional) NoticeTone.INFO else NoticeTone.ERROR)) + previous).take(80))
    }
}
