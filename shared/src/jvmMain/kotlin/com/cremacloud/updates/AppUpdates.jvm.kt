package com.cremacloud.updates

// The desktop build does not enable the Android updater.
internal actual fun installedUpdateBuild(target: UpdateTarget): Int? = null
internal actual fun runningAppVersion(): String? = null
internal actual suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck = UpdateCheck.Unsupported
internal actual suspend fun downloadAppUpdate(
    target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
): String? = null
