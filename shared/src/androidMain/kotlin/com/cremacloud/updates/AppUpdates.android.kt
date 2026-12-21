package com.cremacloud.updates

import android.os.Build
import com.cremacloud.core.CremaAndroidContext

@Suppress("DEPRECATION")
internal actual fun installedUpdateBuild(target: UpdateTarget): Int? {
    if (target != UpdateTarget.ANDROID) return null
    val context = CremaAndroidContext.appContext() ?: return null
    val info = context.packageManager.getPackageInfo(context.packageName, 0)
    if (Build.VERSION.SDK_INT >= 28) return info.longVersionCode.toInt().takeIf {
        info.longVersionCode in 1L..Int.MAX_VALUE.toLong()
    }
    return info.versionCode
}

internal actual fun runningAppVersion(): String? {
    val context = CremaAndroidContext.appContext() ?: return null
    return context.packageManager.getPackageInfo(context.packageName, 0).versionName
}

internal actual suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck =
    ReleaseFeed.check(target, installedUpdateBuild(target))

internal actual suspend fun downloadAppUpdate(
    target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
): String? {
    val context = CremaAndroidContext.appContext() ?: return null
    val root = context.getExternalFilesDir(android.os.Environment.DIRECTORY_DOWNLOADS) ?: return null
    if (target != UpdateTarget.ANDROID) return null
    return ReleaseFeed.download(java.io.File(root, "CreamCloudUpdates"), target, release, progress)
}
