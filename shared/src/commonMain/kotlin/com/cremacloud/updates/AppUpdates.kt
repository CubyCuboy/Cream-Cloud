package com.cremacloud.updates

internal const val RELEASES_PAGE = "https://github.com/CubyCuboy/Cream-Cloud/releases"
internal const val PREVIEW_RELEASE_TAG = "creamcloud-preview"

internal enum class UpdateTarget(val key: String, val extension: String) {
    ANDROID("android", "apk"), WINDOWS("windows", "msi")
}

internal data class UpdateRelease(
    val version: String,
    val build: Int,
    val notes: String,
    val file: String,
    val bytes: Long,
    val sha256: String,
    val label: String = version,
    val tag: String = PREVIEW_RELEASE_TAG
)

internal fun validUpdateTag(tag: String): Boolean =
    tag == PREVIEW_RELEASE_TAG ||
        (tag.length <= 90 && Regex("android-windows-v[0-9]+[.][0-9]+[.][0-9]+").matches(tag))

internal fun windowsVersionBuild(version: String): Int? {
    val parts = version.split(".").map { it.toIntOrNull() ?: return null }
    if (parts.size != 3 || parts.any { it !in 0..999 }) return null
    return parts[0] * 1_000_000 + parts[1] * 1_000 + parts[2]
}

internal fun validUpdateRelease(release: UpdateRelease, target: UpdateTarget): Boolean =
    release.build > 0 && (target != UpdateTarget.WINDOWS || windowsVersionBuild(release.version) == release.build) && release.version.length <= 32 &&
        Regex("[0-9]+[.][0-9]+([.][0-9]+)?").matches(release.version) &&
        Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]" + target.extension).matches(release.file) &&
        ".." !in release.file && release.bytes in 1..1_073_741_824L &&
        Regex("[0-9a-f]{64}").matches(release.sha256) &&
        release.notes.length <= 4000 && release.notes.none { it < ' ' && it !in "\n\r\t" } &&
        release.label.length in 1..48 && Regex("[A-Za-z0-9 ._-]+").matches(release.label) &&
        validUpdateTag(release.tag)

internal enum class UpdateProblem(val key: String) {
    NETWORK("p2_network_error"), SERVER("p2_server_error"), MANIFEST("p2_manifest_error")
}
internal sealed interface UpdateCheck {
    data class Problem(val kind: UpdateProblem, val retryAtMillis: Long = 0L): UpdateCheck
    data object NoChannel : UpdateCheck
    data object Unsupported : UpdateCheck
    data object Current : UpdateCheck
    data object Failed : UpdateCheck
    data class Available(val release: UpdateRelease, val catalog: List<UpdateRelease> = listOf(release)) : UpdateCheck
    data class CatalogCurrent(val catalog: List<UpdateRelease>) : UpdateCheck
}

internal expect suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck
/** Restoring a verified local download requires signed catalog identity too. */
internal expect suspend fun cachedVerifiedUpdate(target: UpdateTarget, candidate: UpdateRelease, legacyTag: Boolean): UpdateRelease?
internal expect fun installedUpdateBuild(target: UpdateTarget): Int?
internal expect fun runningAppVersion(): String?

internal expect suspend fun downloadAppUpdate(
    target: UpdateTarget,
    release: UpdateRelease,
    progress: (Long) -> Unit
): String?

internal enum class UpdateHandoff(val key: String) {
    OPENED("p2_os_opened"), UNTRUSTED("p2_untrusted"), UNAVAILABLE("p2_unavailable"),
    PERMISSION("p2_android_permission"), BUSY("p2_wait_tasks"), UNSIGNED("upd4_unsigned"), MISSING("upd4_missing")
}
internal expect fun installPermissionGranted(): Boolean
internal expect fun openInstallSourceSettings(): Boolean
// Only after a user's Download-and-install choice; a passive release check cannot arm the installer.
internal expect suspend fun openVerifiedInstaller(target: UpdateTarget, release: UpdateRelease, path: String,
    stillIdle: () -> Boolean): UpdateHandoff
