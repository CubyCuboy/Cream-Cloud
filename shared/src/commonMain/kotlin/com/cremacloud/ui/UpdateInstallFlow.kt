package com.cremacloud.ui

import androidx.datastore.preferences.core.*
import com.cremacloud.updates.*

internal enum class InstallGate { NONE, WAIT_IDLE, RETRY, NEED_PERMISSION, REQUESTED_PERMISSION, OPENED, BLOCKED, UNSIGNED }
internal fun shouldDispatchInstaller(gate: InstallGate, foreground: Boolean, idle: Boolean, grant: Boolean): Boolean =
    foreground && idle && (gate == InstallGate.WAIT_IDLE || (gate == InstallGate.REQUESTED_PERMISSION && grant))
internal fun restoreGate(gate: InstallGate, requestedAt: Long, now: Long): InstallGate = when {
    gate == InstallGate.REQUESTED_PERMISSION && now - requestedAt !in 0..1_800_000L -> InstallGate.NEED_PERMISSION
    gate == InstallGate.WAIT_IDLE || gate == InstallGate.NONE -> InstallGate.RETRY
    else -> gate
}
internal data class PendingUpdate(val release: UpdateRelease, val path: String, val gate: InstallGate, val at: Long,
    val legacyTag: Boolean = false)
internal class PendingUpdateStore(private val target: UpdateTarget) {
    private fun key(k:String) = stringPreferencesKey("updates_${target.key}_verified_$k")
    private val fields = listOf("version","build","notes","file","bytes","sha","path","gate","at","label","tag")
    fun clear(p:MutablePreferences) { fields.forEach { p.remove(key(it)) } }
    fun write(p:MutablePreferences,t:PendingUpdate) {
        val r=t.release
        listOf(r.version,r.build.toString(),r.notes,r.file,r.bytes.toString(),r.sha256,t.path,t.gate.name,t.at.toString(),r.label,r.tag)
            .forEachIndexed { i,v -> p[key(fields[i])] = v }
        if (t.legacyTag) p.remove(key("tag"))
    }
    fun read(p:Preferences, installed:Int?, now:Long):PendingUpdate? {
        fun get(k:String) = p[key(k)].orEmpty()
        val ver=get("version"); val build=get("build").toIntOrNull() ?: return null
        val size=get("bytes").toLongOrNull() ?: return null
        val file=get("file"); val sha=get("sha"); val path=get("path"); val notes=get("notes")
        if(installed == null || build <= installed || size !in 1..1073741824L || ver.length > 32 ||
            !ver.matches(Regex("[0-9]+[.][0-9]+([.][0-9]+)?")) ||
            !file.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]"+target.extension)) ||
            ".." in file || !sha.matches(Regex("[a-f0-9]{64}")) || path.length !in 1..4096 || notes.length > 4000) return null
        val label=get("label").ifBlank { ver }
        val legacyTag = p[key("tag")] == null
        val tag = if (legacyTag) PREVIEW_RELEASE_TAG else get("tag")
        val release = UpdateRelease(ver,build,notes,file,size,sha,label,tag)
        if (!validUpdateRelease(release,target)) return null
        val at=get("at").toLongOrNull() ?: 0L
        val gate=InstallGate.entries.firstOrNull { it.name==get("gate") } ?: InstallGate.RETRY
        return PendingUpdate(release,path,restoreGate(gate,at,now),at,legacyTag)
    }
}
