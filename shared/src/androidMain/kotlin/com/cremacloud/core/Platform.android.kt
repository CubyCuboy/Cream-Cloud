package com.cremacloud.core

import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.Environment
import androidx.compose.runtime.Composable
import androidx.core.content.ContextCompat
import com.cremacloud.network.EmbeddedLocalServer
import com.cremacloud.testtransfer.TestTransferServerStore
import com.cremacloud.testtransfer.TransferHistory
import com.cremacloud.network.HttpLocalClient
import com.cremacloud.network.NetworkHelpers
import java.io.File

object CremaAndroidContext {
    @Volatile
    private var appContext: Context? = null

    @Volatile
    private var appFilesDir: File? = null

    @Volatile
    private var downloadsDir: File? = null

    fun init(context: Context) {
        val appCtx = context.applicationContext
        appContext = appCtx
        // Raíz visible por el usuario (Android/data/<paquete>/files) para que las
        // carpetas de CremaCloud puedan encontrarse con un explorador de archivos.
        val extRoot = appCtx.getExternalFilesDir(null)
        appFilesDir = File(extRoot ?: appCtx.filesDir, "crema_cloud_server")
        val extDownloads = appCtx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS)
        downloadsDir = File(extDownloads ?: extRoot ?: appCtx.filesDir, "CremaCloudTest")
    }

    fun appContext(): Context? = appContext

    internal fun storageRootPath(): String {
        return appFilesDir?.absolutePath
            ?: File(System.getProperty("java.io.tmpdir"), "crema_cloud_server").absolutePath
    }

    internal fun downloadsRootPath(): String {
        return downloadsDir?.absolutePath ?: storageRootPath()
    }

    internal fun deviceNameFile(): File {
        return File(appFilesDir ?: File(System.getProperty("java.io.tmpdir"), "crema_cloud_server"), "device_name.txt")
    }
}

actual fun getPlatformInfo(): PlatformInfo {
    val model = Build.MODEL?.takeIf { it.isNotBlank() } ?: "Android"
    return PlatformInfo(
        osDisplayName = "Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})",
        defaultDeviceName = model,
        deviceType = if ((CremaAndroidContext.appContext()?.resources?.configuration?.smallestScreenWidthDp ?: 0) >= 600)
            DeviceType.ANDROID_TABLET else DeviceType.ANDROID_CEMU,
        defaultStorageRoot = CremaAndroidContext.storageRootPath()
    )
}

actual fun getLocalLanAddresses(): List<String> = NetworkHelpers.enumerateLocalLanIpv4Addresses()

actual fun createLocalServerEngine(): LocalServerEngine =
    EmbeddedLocalServer(TestTransferServerStore(recordHistory = TransferHistory::recordOnServer))

actual fun createLocalClientTransport(): LocalClientTransport = HttpLocalClient()

actual fun currentIsoTimestamp(): String = NetworkHelpers.currentIsoUtc()

actual fun loadPersistedDeviceName(): String? {
    return runCatching {
        val f = CremaAndroidContext.deviceNameFile()
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun persistDeviceName(name: String) {
    runCatching {
        CremaAndroidContext.deviceNameFile().apply {
            parentFile?.mkdirs()
            writeText(name.trim())
        }
    }
}

actual fun loadPersistedStartupDestination(): String? {
    return runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "startup_destination.txt")
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun persistStartupDestination(value: String) {
    runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "startup_destination.txt")
        f.parentFile?.mkdirs()
        f.writeText(value.trim())
    }
}

actual fun loadPersistedUiMode(): String? {
    return runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "ui_mode.txt")
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun persistUiMode(value: String) {
    runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "ui_mode.txt")
        f.parentFile?.mkdirs()
        f.writeText(value.trim())
    }
}

actual fun loadPersistedReceiveAlways(): Boolean {
    return runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "receive_always.txt")
        f.isFile && f.readText().trim() == "1"
    }.getOrDefault(false)
}

actual fun persistReceiveAlways(value: Boolean) {
    runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "receive_always.txt")
        f.parentFile?.mkdirs()
        f.writeText(if (value) "1" else "0")
    }
}

actual fun loadPersistedHiddenHistoryIds(): List<String> {
    return runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "hidden_history_ids.txt")
        if (f.isFile) f.readLines().map { it.trim() }.filter { it.isNotEmpty() } else emptyList()
    }.getOrDefault(emptyList())
}

actual fun persistHiddenHistoryIds(ids: List<String>) {
    runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), "hidden_history_ids.txt")
        f.parentFile?.mkdirs()
        f.writeText(ids.distinct().joinToString("\n"))
    }
}

@Composable
actual fun PlatformBackHandler(enabled: Boolean, onBack: () -> Unit) {
    androidx.activity.compose.BackHandler(enabled = enabled, onBack = onBack)
}

actual fun startBackgroundService() {
    val ctx = CremaAndroidContext.appContext() ?: return
    runCatching {
        val intent = Intent(ctx, ConnectionForegroundService::class.java)
        ContextCompat.startForegroundService(ctx, intent)
    }
}

actual fun stopBackgroundService() {
    val ctx = CremaAndroidContext.appContext() ?: return
    runCatching { ctx.stopService(Intent(ctx, ConnectionForegroundService::class.java)) }
}

