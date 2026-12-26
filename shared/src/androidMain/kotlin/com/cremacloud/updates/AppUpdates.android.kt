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

private fun androidSignedFeedDirectory(): java.io.File? =
    CremaAndroidContext.appContext()?.filesDir?.resolve("CreamCloudSignedFeed")

internal actual suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck {
    val directory = androidSignedFeedDirectory() ?: return UpdateCheck.Unsupported
    return ReleaseFeed.check(directory, target, installedUpdateBuild(target))
}

internal actual suspend fun cachedVerifiedUpdate(target: UpdateTarget, candidate: UpdateRelease,
    legacyTag: Boolean): UpdateRelease? = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
    if (target != UpdateTarget.ANDROID) return@withContext null
    val directory = androidSignedFeedDirectory() ?: return@withContext null
    ReleaseFeed.authorizedCachedRelease(directory, target, candidate, legacyTag)
}

internal actual suspend fun downloadAppUpdate(
    target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
): String? {
    val context = CremaAndroidContext.appContext() ?: return null
    val root = context.getExternalFilesDir(android.os.Environment.DIRECTORY_DOWNLOADS) ?: return null
    if (target != UpdateTarget.ANDROID) return null
    val feed = androidSignedFeedDirectory() ?: return null
    return ReleaseFeed.download(java.io.File(root, "CreamCloudUpdates"), feed, target, release, progress)
}

internal actual fun installPermissionGranted(): Boolean =
    if (Build.VERSION.SDK_INT < 26) true else
        CremaAndroidContext.appContext()?.packageManager?.canRequestPackageInstalls() == true
internal actual fun openInstallSourceSettings(): Boolean {
    if (Build.VERSION.SDK_INT < 26) return false
    val context = CremaAndroidContext.appContext() ?: return false
    return try {
        val intent = android.content.Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
            android.net.Uri.fromParts("package",context.packageName,null))
            .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
        context.startActivity(intent); true
    } catch (_: Exception) { false }
}

@Suppress("DEPRECATION")
internal actual suspend fun openVerifiedInstaller(target: UpdateTarget, release: UpdateRelease, path: String,
    stillIdle: () -> Boolean): UpdateHandoff {
    val context = CremaAndroidContext.appContext() ?: return UpdateHandoff.UNAVAILABLE
    val parent = context.getExternalFilesDir(android.os.Environment.DIRECTORY_DOWNLOADS) ?: return UpdateHandoff.UNAVAILABLE
    if (target != UpdateTarget.ANDROID) return UpdateHandoff.UNAVAILABLE
    val file = java.io.File(path)
    if (!file.isFile) return UpdateHandoff.MISSING
    try {
        val verified = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
            val feed = androidSignedFeedDirectory() ?: return@withContext false
            if (ReleaseFeed.authorizedCachedRelease(feed,target,release) == null ||
                !ReleaseFeed.verifiedLocal(java.io.File(parent,"CreamCloudUpdates"),target,release,file))
                return@withContext false
            val pm = context.packageManager
            val flags = android.content.pm.PackageManager.GET_SIGNATURES
            val candidate = pm.getPackageArchiveInfo(file.absolutePath, flags) ?: return@withContext false
            val local = pm.getPackageInfo(context.packageName, flags)
            val next = if (Build.VERSION.SDK_INT >= 28) candidate.longVersionCode else candidate.versionCode.toLong()
            val current = if (Build.VERSION.SDK_INT >= 28) local.longVersionCode else local.versionCode.toLong()
            val signers = local.signatures?.toSet().orEmpty()
            candidate.packageName == context.packageName && next == release.build.toLong() && next > current &&
                signers.isNotEmpty() && signers == candidate.signatures?.toSet()
        }
        if (!verified) return UpdateHandoff.UNTRUSTED
        if (!stillIdle()) return UpdateHandoff.BUSY
        if (Build.VERSION.SDK_INT >= 26 && !context.packageManager.canRequestPackageInstalls())
            return UpdateHandoff.PERMISSION
        val uri = androidx.core.content.FileProvider.getUriForFile(context, context.packageName + ".fileprovider", file)
        val intent = android.content.Intent(android.content.Intent.ACTION_VIEW)
            .setDataAndType(uri, "application/vnd.android.package-archive")
            .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK or android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
        context.startActivity(intent)
        return UpdateHandoff.OPENED
    } catch (cancel: kotlinx.coroutines.CancellationException) { throw cancel }
      catch (_: Exception) { return UpdateHandoff.UNAVAILABLE }
}
