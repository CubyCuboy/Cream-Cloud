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
    var catalog by mutableStateOf<List<UpdateRelease>>(emptyList()); private set
    private var nextAutomaticCheck = 0L
    private var automaticFailures = 0
    var browsingCatalog by mutableStateOf(false)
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
    private val pending = PendingUpdateStore(target)
    var gate by mutableStateOf(InstallGate.NONE); private set
    var foreground by mutableStateOf(false); private set
    private var grantRequestedAt = 0L
    private var restored = false
    // Explicit authorization for one release; intentionally never persisted.
    private var unsignedConsent: UpdateRelease? = null
    private fun now() = Clock.System.now().toEpochMilliseconds()
    private suspend fun recordGate(value:InstallGate) {
        val r=(result as? UpdateCheck.Available)?.release ?: return
        val saved=path ?: return
        gate=value
        themeDataStore.edit { pending.write(it,PendingUpdate(r,saved,value,grantRequestedAt)) }
    }
    fun visibility(active:Boolean) { foreground=active; pump() }
    fun workspaceAvailable(idle:Boolean) { idleForInstaller=idle; pump() }
    /** Consume the one-shot authorization before the first suspend, never on a render alone. */
    private fun pump() {
        if (!restored || openingInstaller || downloading || checking) return
        val r=(result as? UpdateCheck.Available)?.release ?: return
        val saved=path ?: return
        if(gate == InstallGate.REQUESTED_PERMISSION && restoreGate(gate,grantRequestedAt,now()) != gate) {
            gate=InstallGate.NEED_PERMISSION
            return
        }
        if(!shouldDispatchInstaller(gate, foreground,idleForInstaller,
                gate == InstallGate.REQUESTED_PERMISSION && installPermissionGranted())) return
        gate=InstallGate.RETRY
        openingInstaller=true
        val acceptedUnsigned = target==UpdateTarget.WINDOWS && unsignedConsent==r
        unsignedConsent=null
        scope.launch {
            try {
                recordGate(InstallGate.RETRY)
                val first=openVerifiedInstaller(target,r,saved) { foreground && idleForInstaller }
                val outcome=if(first==UpdateHandoff.UNSIGNED && acceptedUnsigned && foreground && idleForInstaller)
                    openVerifiedUnsignedWindowsInstaller(target,r,saved,true) {
                        foreground && idleForInstaller && (result as? UpdateCheck.Available)?.release==r && path==saved
                    } else first
                handoffResult=outcome
                when(outcome) {
                    UpdateHandoff.OPENED -> {
                        recordGate(InstallGate.OPENED)
                        themeDataStore.edit { it[handedOff]=r.build; it[installedResult]="p2_pending_install" }
                    }
                    UpdateHandoff.MISSING -> {
                        themeDataStore.edit { pending.clear(it) }
                        path=null; gate=InstallGate.NONE; downloadFailed=true
                    }
                    UpdateHandoff.PERMISSION -> recordGate(InstallGate.NEED_PERMISSION)
                    UpdateHandoff.BUSY -> recordGate(InstallGate.WAIT_IDLE)
                    UpdateHandoff.UNTRUSTED -> recordGate(InstallGate.BLOCKED)
                    UpdateHandoff.UNSIGNED -> recordGate(InstallGate.UNSIGNED)
                    UpdateHandoff.UNAVAILABLE -> recordGate(InstallGate.RETRY)
                }
            } catch (cancel:CancellationException) { throw cancel }
              catch (_:Exception) { gate=InstallGate.RETRY; handoffResult=UpdateHandoff.UNAVAILABLE }
            finally { openingInstaller=false }
        }
    }
    /** Temporary Windows beta path: explicit consent for this verified package
     * on the visible warning. Never persists the unsigned authorization. */
    fun confirmUnsignedInstaller() {
        if (target != UpdateTarget.WINDOWS || gate != InstallGate.UNSIGNED ||
            openingInstaller || checking || downloading || !foreground || !idleForInstaller) return
        val r=(result as? UpdateCheck.Available)?.release ?: return
        val saved=path ?: return
        openingInstaller=true
        scope.launch {
            try {
                val outcome=openVerifiedUnsignedWindowsInstaller(target,r,saved,true) {
                    foreground && idleForInstaller && gate==InstallGate.UNSIGNED &&
                        (result as? UpdateCheck.Available)?.release==r && path==saved
                }
                handoffResult=outcome
                when(outcome) {
                    UpdateHandoff.OPENED -> {
                        recordGate(InstallGate.OPENED)
                        themeDataStore.edit { it[handedOff]=r.build; it[installedResult]="p2_pending_install" }
                    }
                    UpdateHandoff.MISSING -> {
                        themeDataStore.edit { pending.clear(it) }
                        path=null; gate=InstallGate.NONE; downloadFailed=true
                    }
                    UpdateHandoff.UNTRUSTED -> recordGate(InstallGate.BLOCKED)
                    else -> recordGate(InstallGate.UNSIGNED)
                }
            } catch(cancel:CancellationException) { throw cancel }
              catch(_:Exception) { gate=InstallGate.UNSIGNED; handoffResult=UpdateHandoff.UNAVAILABLE }
            finally { openingInstaller=false }
        }
    }
    fun continueInstall() {
        if (openingInstaller || checking || downloading || !foreground || path == null) return
        when (gate) {
            InstallGate.BLOCKED,InstallGate.UNSIGNED -> return
            InstallGate.NEED_PERMISSION,InstallGate.REQUESTED_PERMISSION -> {
                if(!installPermissionGranted()) {
                    openingInstaller=true
                    scope.launch {
                        try {
                            grantRequestedAt=now(); recordGate(InstallGate.REQUESTED_PERMISSION)
                            if (!foreground || !idleForInstaller || !openInstallSourceSettings()) {
                                recordGate(InstallGate.NEED_PERMISSION)
                                handoffResult=if(idleForInstaller) UpdateHandoff.UNAVAILABLE else UpdateHandoff.BUSY
                            }
                        } catch(cancel:CancellationException) { throw cancel }
                          catch(_:Exception) { gate=InstallGate.NEED_PERMISSION; handoffResult=UpdateHandoff.UNAVAILABLE }
                        finally { openingInstaller=false }
                    }
                    return
                }
            }
            else -> Unit
        }
        handoffResult=null; gate=InstallGate.WAIT_IDLE; pump()
    }
    private var started = false
    suspend fun startOnce() {
        if (started) return
        started = true
        val snapshot = themeDataStore.edit {
            val expected = it[handedOff]
            if (expected != null && (installed ?: 0) >= expected) {
                it[installedResult] = "p2_verified_install"; it.remove(handedOff)
            }
        }
        val existing=pending.read(snapshot,installed,now())
        val trusted = existing?.let { cachedVerifiedUpdate(target,it.release,it.legacyTag) }
        if(existing != null && trusted != null) {
            result=UpdateCheck.Available(trusted); path=existing.path
            gate=existing.gate; grantRequestedAt=existing.at
            // Upgrade pre-1.1 pending metadata only after matching the verified
            // signed catalog; notes, label and asset tag come from that catalog.
            if (existing.legacyTag || trusted != existing.release)
                themeDataStore.edit { pending.write(it, existing.copy(release=trusted,legacyTag=false)) }
        } else {
            // Retain the downloaded file. A new signed check can reuse it by
            // checksum, but unverified old metadata never resumes an installer.
            themeDataStore.edit { pending.clear(it) }
        }
        restored=true
        // A previously authorized permission return takes precedence over the startup check.
        pump()
    }
    suspend fun pollAutomatically() {
        while (currentCoroutineContext().isActive) {
            if (foreground && idleForInstaller && !browsingCatalog && !reviewing && offer == null && path == null &&
                !checking && !downloading && !openingInstaller && now() >= nextAutomaticCheck &&
                settings.first().policy.automatic) {
                check(true)
            }
            delay(1_000)
        }
    }
    fun manual() { scope.launch { check(false) } }
    fun selectVersion(build: Int) {
        if (checking || downloading || openingInstaller || path != null || reviewing ||
            result !is UpdateCheck.Available) return
        val picked = catalog.firstOrNull { it.build == build } ?: return
        if (picked.build <= (installed ?: return)) return
        result = UpdateCheck.Available(picked, catalog)
        offer = null
    }
    private suspend fun check(background: Boolean) {
        if (checking || downloading || openingInstaller || (background && (!foreground || !idleForInstaller || path != null))) return
        checking = true
        try {
            val outcome = checkAppUpdate(target)
            if (outcome is UpdateCheck.Available) catalog = outcome.catalog
            else if (outcome is UpdateCheck.CatalogCurrent) catalog = outcome.catalog
            else if (outcome == UpdateCheck.NoChannel || outcome == UpdateCheck.Unsupported) catalog = emptyList()
            val failed = outcome is UpdateCheck.Problem || outcome == UpdateCheck.Failed
            automaticFailures = if (failed) (automaticFailures + 1).coerceAtMost(5) else 0
            nextAutomaticCheck = maxOf(now() + (30_000L shl automaticFailures),
                (outcome as? UpdateCheck.Problem)?.retryAtMillis ?: 0L)
            val candidate = (outcome as? UpdateCheck.Available)?.release
            val prior=(result as? UpdateCheck.Available)?.release
            val keepOffline=path != null && (outcome is UpdateCheck.Problem || outcome == UpdateCheck.Failed)
            val samePackage = prior != null && candidate != null && prior.copy(notes=candidate.notes)==candidate
            if (!keepOffline && !samePackage) {
                path=null; downloadFailed=false; handoffResult=null; gate=InstallGate.NONE; unsignedConsent=null
                themeDataStore.edit { pending.clear(it) }
            }
            if(!keepOffline) result=outcome
            if (!background) cues.tryEmit(if (outcome is UpdateCheck.Problem || outcome == UpdateCheck.Failed)
                WorkspaceCue.ERROR else WorkspaceCue.RESULTS)
            val statusKey = updateStatusKey(outcome)
            val p = themeDataStore.edit {
                it[checked] = currentIsoTimestamp()
                it[status] = statusKey
                if (outcome is UpdateCheck.Problem || outcome == UpdateCheck.Failed) it[fault] = statusKey
            }
            offer = if (background && path == null && candidate != null && decode(p).policy.mayPrompt(candidate.build,
                installed, Clock.System.now().toEpochMilliseconds())) candidate else null
        } catch (cancel: CancellationException) { throw cancel }
          catch (_: Exception) {
              automaticFailures = (automaticFailures + 1).coerceAtMost(5)
              nextAutomaticCheck = now() + (30_000L shl automaticFailures)
              if (path == null) result = UpdateCheck.Failed
          }
        finally { checking = false; pump() }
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
                if (action == UpdateChoice.SKIP) it[skippedName] = release.label
            }
        }
    }
    fun review() {
        val release = offer
        offer = null; reviewing = true
        // Visiting the notice counts as acknowledging it; another alert for the same build waits.
        if (release != null) scope.launch {
            themeDataStore.edit {
                it[snooze] = release.build
                it[until] = now() + 86_400_000L
            }
        }
    }
    fun close() { reviewing = false }
    fun downloadAndInstall(acceptUnsigned: Boolean = false) {
        val release = (result as? UpdateCheck.Available)?.release ?: return
        if (checking || downloading || openingInstaller || path != null || !foreground) return
        unsignedConsent=if(target==UpdateTarget.WINDOWS && acceptUnsigned) release else null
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
                else recordGate(InstallGate.WAIT_IDLE)
            } catch (cancel: CancellationException) { throw cancel }
              catch (_: Exception) { downloadFailed = true }
            finally {
                downloading = false
                if (path != null || downloadFailed) cues.tryEmit(if (downloadFailed) WorkspaceCue.ERROR else WorkspaceCue.SUCCESS)
                pump()
            }
        }
    }
}
internal fun updateStatusKey(result: UpdateCheck): String = when (result) {
    UpdateCheck.NoChannel -> "ui_todavia_no_hay_un_036e959b"
    UpdateCheck.Unsupported -> "ui_esta_compilacion_no_admite_996fca75"
    is UpdateCheck.CatalogCurrent, UpdateCheck.Current -> "ui_ya_tienes_la_version_04b90313"
    UpdateCheck.Failed -> "ui_no_se_pudo_consultar_69996628"
    is UpdateCheck.Problem -> result.kind.key
    is UpdateCheck.Available -> "p2_available"
}
internal val LocalUpdateSession = staticCompositionLocalOf<UpdateSession> { error("Update session unavailable") }
@Composable internal fun UpdateSessionProvider(mobile: Boolean, content: @Composable () -> Unit) {
    val scope = rememberCoroutineScope()
    val session = remember(mobile, scope) { UpdateSession(if(mobile) UpdateTarget.ANDROID else UpdateTarget.WINDOWS, scope) }
    val life=androidx.lifecycle.compose.LocalLifecycleOwner.current.lifecycle
    DisposableEffect(life,session) {
        val observer=androidx.lifecycle.LifecycleEventObserver { _,_ ->
            session.visibility(life.currentState.isAtLeast(androidx.lifecycle.Lifecycle.State.RESUMED))
        }
        life.addObserver(observer)
        session.visibility(life.currentState.isAtLeast(androidx.lifecycle.Lifecycle.State.RESUMED))
        onDispose { life.removeObserver(observer); session.visibility(false) }
    }
    val cue by rememberUpdatedState(LocalWorkspaceCue.current)
    LaunchedEffect(session) { session.cues.collect { cue(it) } }
    CompositionLocalProvider(LocalUpdateSession provides session, content = content)
}
