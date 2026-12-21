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

internal sealed interface UpdateCheck {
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
