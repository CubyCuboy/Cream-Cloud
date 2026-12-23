package com.cremacloud.ui

import androidx.compose.runtime.*
import androidx.datastore.preferences.core.*
import com.cremacloud.core.currentIsoTimestamp
import com.cremacloud.core.WorkspaceCue
import kotlinx.coroutines.flow.MutableSharedFlow
import com.cremacloud.updates.*
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlin.time.Clock

internal data class UpdateNoticePolicy(val automatic: Boolean = true, val skipped: Int = 0,
    val snoozed: Int = 0, val until: Long = 0L) {
    fun mayPrompt(build: Int, installed: Int?, now: Long) = automatic && installed != null &&
        build > installed && build != skipped && (build != snoozed || now >= until)
}
internal enum class UpdateChoice { LATER, SKIP, DISABLE }
internal fun UpdateNoticePolicy.after(action: UpdateChoice, build: Int, now: Long) = when (action) {
    UpdateChoice.LATER -> copy(snoozed = build, until = now + 24L * 60 * 60 * 1000)
    UpdateChoice.SKIP -> copy(skipped = build)
    UpdateChoice.DISABLE -> copy(automatic = false)
}
internal data class UpdateSettings(val policy: UpdateNoticePolicy, val skippedVersion: String,
    val checked: String, val status: String, val errorKey: String, val installation: String)

internal class UpdateSession(val target: UpdateTarget, private val scope: CoroutineScope) {
    val cues = MutableSharedFlow<WorkspaceCue>(extraBufferCapacity = 8)
    private fun key(name: String) = "updates_${target.key}_$name"
    internal val automaticPreferenceKey = booleanPreferencesKey(key("auto"))
    private val auto get() = automaticPreferenceKey
    private val skip = intPreferencesKey(key("skip"))
    private val skippedName = stringPreferencesKey(key("skip_version"))
    private val snooze = intPreferencesKey(key("snooze_build"))
    private val until = longPreferencesKey(key("snooze_until"))
    private val checked = stringPreferencesKey(key("checked"))
    private val status = stringPreferencesKey(key("status"))
    private val handedOff = intPreferencesKey(key("installer_build"))
    private val installedResult = stringPreferencesKey(key("installation_result"))
    private val fault = stringPreferencesKey(key("last_fault"))
    private fun decode(p: Preferences) = UpdateSettings(UpdateNoticePolicy(p[auto] ?: true,
        p[skip] ?: 0,p[snooze] ?: 0,p[until] ?: 0), p[skippedName].orEmpty(),
        p[checked].orEmpty(),p[status].orEmpty(),p[fault].orEmpty(),p[installedResult].orEmpty())
    val settings = themeDataStore.data.map(::decode)
    val installed by lazy { installedUpdateBuild(target) }
    var result by mutableStateOf<UpdateCheck?>(null); private set
    var checking by mutableStateOf(false); private set
    var offer by mutableStateOf<UpdateRelease?>(null); private set
    var reviewing by mutableStateOf(false); private set
    var downloading by mutableStateOf(false); private set
    var received by mutableLongStateOf(0L); private set
    var path by mutableStateOf<String?>(null); private set
    var downloadFailed by mutableStateOf(false); private set
    var idleForInstaller by mutableStateOf(false)
    var openingInstaller by mutableStateOf(false); private set
    var handoffResult by mutableStateOf<UpdateHandoff?>(null); private set
    fun handoff() {
        val release = (result as? UpdateCheck.Available)?.release ?: return
        val saved = path ?: return
        if (!idleForInstaller || openingInstaller) return
        openingInstaller = true
        scope.launch {
            try {
                handoffResult = openVerifiedInstaller(target, release, saved) { idleForInstaller }
                if (handoffResult == UpdateHandoff.OPENED) themeDataStore.edit {
                    it[handedOff] = release.build; it[installedResult] = "p2_pending_install"
                }
            }
            finally { openingInstaller = false }
        }
    }
    private var started = false
    suspend fun startOnce() {
        if (started) return
        started = true
        themeDataStore.edit {
            val expected = it[handedOff]
            if (expected != null && (installed ?: 0) >= expected) {
                it[installedResult] = "p2_verified_install"; it.remove(handedOff)
            }
        }
        if (settings.first().policy.automatic) check(true)
    }
    fun manual() { scope.launch { check(false) } }
    private suspend fun check(background: Boolean) {
        if (checking || downloading) return
        checking = true
        try {
            val outcome = checkAppUpdate(target)
            val candidate = (outcome as? UpdateCheck.Available)?.release
            if (candidate != (result as? UpdateCheck.Available)?.release) { path = null; downloadFailed = false; handoffResult = null }
            result = outcome
            if (!background) cues.tryEmit(if (outcome is UpdateCheck.Problem || outcome == UpdateCheck.Failed)
                WorkspaceCue.ERROR else WorkspaceCue.RESULTS)
            val statusKey = updateStatusKey(outcome)
            val p = themeDataStore.edit {
                it[checked] = currentIsoTimestamp()
                it[status] = statusKey
                if (outcome is UpdateCheck.Problem || outcome == UpdateCheck.Failed) it[fault] = statusKey
            }
            offer = if (background && candidate != null && decode(p).policy.mayPrompt(candidate.build,
                installed, Clock.System.now().toEpochMilliseconds())) candidate else null
        } catch (cancel: CancellationException) { throw cancel }
          catch (_: Exception) { result = UpdateCheck.Failed }
        finally { checking = false }
    }
    fun automatic(enabled: Boolean) {
        if (!enabled) offer = null
        scope.launch { themeDataStore.edit { it[auto] = enabled } }
    }
    fun decide(action: UpdateChoice) {
        val release = offer ?: return
        offer = null
        scope.launch {
            themeDataStore.edit {
                val updated = decode(it).policy.after(action, release.build, Clock.System.now().toEpochMilliseconds())
                it[auto] = updated.automatic; it[skip] = updated.skipped
                it[snooze] = updated.snoozed; it[until] = updated.until
                if (action == UpdateChoice.SKIP) it[skippedName] = release.version
            }
        }
    }
    fun review() { offer = null; reviewing = true }
    fun close() { reviewing = false }
    fun download() {
        val release = (result as? UpdateCheck.Available)?.release ?: return
        if (checking || downloading || path != null) return
        downloading = true; downloadFailed = false; received = 0L; cues.tryEmit(WorkspaceCue.START)
        scope.launch {
            try {
                var lastPercent = -1
                var lastCueMilestone = 0
                path = downloadAppUpdate(target, release) { bytes ->
                    val percent = (bytes * 100 / release.bytes).toInt()
                    if (percent != lastPercent) { lastPercent = percent; received = bytes }
                    val milestone = percent / 25
                    if (milestone in 1..3 && milestone > lastCueMilestone) {
                        lastCueMilestone = milestone; cues.tryEmit(WorkspaceCue.TAB)
                    }
                }
                downloadFailed = path == null
                if (downloadFailed) themeDataStore.edit { it[fault] = "p2_package_error" }
            } catch (cancel: CancellationException) { throw cancel }
              catch (_: Exception) { downloadFailed = true }
            finally {
                downloading = false
                if (path != null || downloadFailed) cues.tryEmit(if (downloadFailed) WorkspaceCue.ERROR else WorkspaceCue.SUCCESS)
            }
        }
    }
}
internal fun updateStatusKey(result: UpdateCheck): String = when (result) {
    UpdateCheck.NoChannel -> "ui_todavia_no_hay_un_036e959b"
    UpdateCheck.Unsupported -> "ui_esta_compilacion_no_admite_996fca75"
    UpdateCheck.Current -> "ui_ya_tienes_la_version_04b90313"
    UpdateCheck.Failed -> "ui_no_se_pudo_consultar_69996628"
    is UpdateCheck.Problem -> result.kind.key
    is UpdateCheck.Available -> "p2_available"
}
internal val LocalUpdateSession = staticCompositionLocalOf<UpdateSession> { error("Update session unavailable") }
@Composable internal fun UpdateSessionProvider(mobile: Boolean, content: @Composable () -> Unit) {
    val scope = rememberCoroutineScope()
    val session = remember(mobile, scope) { UpdateSession(if(mobile) UpdateTarget.ANDROID else UpdateTarget.WINDOWS, scope) }
    val cue by rememberUpdatedState(LocalWorkspaceCue.current)
    LaunchedEffect(session) { session.cues.collect { cue(it) } }
    CompositionLocalProvider(LocalUpdateSession provides session, content = content)
}
