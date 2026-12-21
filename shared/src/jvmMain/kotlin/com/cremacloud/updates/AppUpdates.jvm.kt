package com.cremacloud.updates

internal actual fun installedUpdateBuild(target: UpdateTarget): Int? {
    if (target != UpdateTarget.WINDOWS || !System.getProperty("os.name").startsWith("Windows", ignoreCase = true)) return null
    val version = runningAppVersion() ?: return null
    val parts = version.split(".").map { it.toIntOrNull() ?: return null }
    if (parts.size != 3 || parts.any { it !in 0..999 }) return null
    return parts[0] * 1_000_000 + parts[1] * 1_000 + parts[2]
}

internal actual fun runningAppVersion(): String? =
    object {}.javaClass.getResource("/creamcloud-update-version.txt")
        ?.openStream()?.bufferedReader()?.use { it.readLine() }

internal actual suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck =
    ReleaseFeed.check(target, installedUpdateBuild(target))

internal actual suspend fun downloadAppUpdate(
    target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
): String? {
    if (installedUpdateBuild(target) == null) return null
    val local = System.getenv("LOCALAPPDATA") ?: return null
    return ReleaseFeed.download(java.io.File(local, "CreamCloud/Updates"), target, release, progress)
}
