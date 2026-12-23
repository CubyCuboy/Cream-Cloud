package com.cremacloud.updates

internal const val RELEASES_PAGE = "https://github.com/CubyCuboy/Cream-Cloud/releases"

internal enum class UpdateTarget(val key: String, val extension: String) {
    ANDROID("android", "apk"), WINDOWS("windows", "msi")
}

internal data class UpdateRelease(
    val version: String,
    val build: Int,
    val notes: String,
    val file: String,
    val bytes: Long,
    val sha256: String
)

internal enum class UpdateProblem(val key: String) {
    NETWORK("p2_network_error"), SERVER("p2_server_error"), MANIFEST("p2_manifest_error")
}
internal sealed interface UpdateCheck {
    data class Problem(val kind: UpdateProblem): UpdateCheck
    data object NoChannel : UpdateCheck
    data object Unsupported : UpdateCheck
    data object Current : UpdateCheck
    data object Failed : UpdateCheck
    data class Available(val release: UpdateRelease) : UpdateCheck
}

internal expect suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck
internal expect fun installedUpdateBuild(target: UpdateTarget): Int?
internal expect fun runningAppVersion(): String?

internal expect suspend fun downloadAppUpdate(
    target: UpdateTarget,
    release: UpdateRelease,
    progress: (Long) -> Unit
): String?

internal enum class UpdateHandoff(val key: String) {
    OPENED("p2_os_opened"), UNTRUSTED("p2_untrusted"), UNAVAILABLE("p2_unavailable"),
    PERMISSION("p2_android_permission"), BUSY("p2_wait_tasks")
}
// Never called by an automatic check: requires an explicit button after the verified download.
internal expect suspend fun openVerifiedInstaller(target: UpdateTarget, release: UpdateRelease, path: String,
    stillIdle: () -> Boolean): UpdateHandoff
