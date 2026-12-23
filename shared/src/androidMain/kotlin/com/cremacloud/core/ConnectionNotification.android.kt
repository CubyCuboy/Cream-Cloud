package com.cremacloud.core

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import java.io.File

// Notificación de estado de conexión (solo Android).
// Muestra por dónde está conectado Crema Cloud (USB/LAN), a dónde apunta,
// si la verificación está completa y permite cerrar la conexión.

object ConnectionNotificationController {
    private const val CHANNEL_ID = "crema_connection_status"
    private const val NOTIFICATION_ID = 1001
    const val ACTION_CLOSE = "com.cremacloud.action.CLOSE_CONNECTION"

    @Volatile
    var onCloseHandler: (() -> Unit)? = null

    @Volatile
    private var lastInfo: ConnectionNotificationInfo? = null

    fun ensureChannel(context: Context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
            val channel = NotificationChannel(
                CHANNEL_ID,
                if (AppLocalization.startup == LocalizationStartup.READY) tr("android_connection_channel_name")
                else context.applicationInfo.loadLabel(context.packageManager),
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                if (AppLocalization.startup == LocalizationStartup.READY)
                    description = tr("android_connection_channel_description")
                setShowBadge(false)
            }
            nm.createNotificationChannel(channel)
        }
    }

    const val TRANSFER_TAG = "creamcloud.transfer"

    fun clearTransfers(context: Context) {
        val manager = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        manager.activeNotifications.filter { it.tag == TRANSFER_TAG }.forEach { manager.cancel(it.tag, it.id) }
    }

    fun showPlain(context: Context, title: String, message: String, deviceType: DeviceType? = null) {
        ensureChannel(context)
        if (Build.VERSION.SDK_INT >= 33 &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        val nm = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val builder = NotificationCompat.Builder(context, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(title)
            .setContentText(message)
            .setStyle(NotificationCompat.BigTextStyle().bigText(message))
            .setOnlyAlertOnce(true)
            .setAutoCancel(true)
            .setCategory(NotificationCompat.CATEGORY_STATUS)
        if (deviceType != null) builder.setLargeIcon(disconnectedDeviceIcon(deviceType))
        nm.notify(TRANSFER_TAG, (System.currentTimeMillis() % 10000).toInt(), builder.build())
    }

    fun update(context: Context, info: ConnectionNotificationInfo?) {
        lastInfo = info
        val nm = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        if (info == null || !info.visible) {
            nm.cancel(NOTIFICATION_ID)
            return
        }
        // The service or Activity will replay the stored state after loading the
        // catalog; do not publish user-facing resource keys during startup.
        if (AppLocalization.startup != LocalizationStartup.READY) return
        ensureChannel(context)
        if (Build.VERSION.SDK_INT >= 33 &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }

        val status = if (info.verified) tr("android_connected_verified") else tr("android_unverified_connection")
        val server = info.serverLabel ?: info.targetAddress.ifBlank { "—" }
        val contentText = tr("android_connection_content", status, info.transportLabel, server)

        val openPi = context.packageManager.getLaunchIntentForPackage(context.packageName)?.let { launch ->
            PendingIntent.getActivity(
                context,
                0,
                launch,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
            )
        }

        val closeIntent = Intent(context, ConnectionActionReceiver::class.java).setAction(ACTION_CLOSE)
        val closePi = PendingIntent.getBroadcast(
            context,
            1,
            closeIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        val builder = NotificationCompat.Builder(context, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(tr("android_connection_title", info.transportLabel))
            .setContentText(contentText)
            .setStyle(NotificationCompat.BigTextStyle().bigText(contentText))
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setCategory(NotificationCompat.CATEGORY_STATUS)
            .addAction(0, tr("android_close_connection"), closePi)

        if (openPi != null) {
            builder.setContentIntent(openPi)
        }

        nm.notify(NOTIFICATION_ID, builder.build())
    }

    fun refreshLast(context: Context) {
        update(context, lastInfo)
    }
}

class ConnectionActionReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action == ConnectionNotificationController.ACTION_CLOSE) {
            ConnectionNotificationController.onCloseHandler?.invoke()
        }
    }
}

actual fun updateConnectionNotification(info: ConnectionNotificationInfo?) {
    val ctx = CremaAndroidContext.appContext() ?: return
    ConnectionNotificationController.update(ctx, info)
}

actual fun setConnectionCloseHandler(handler: (() -> Unit)?) {
    ConnectionNotificationController.onCloseHandler = handler
}

actual fun showDesktopNotification(title: String, message: String, onClick: (() -> Unit)?) = Unit

private fun disconnectedDeviceIcon(type: DeviceType): android.graphics.Bitmap {
    val bitmap = android.graphics.Bitmap.createBitmap(64, 64, android.graphics.Bitmap.Config.ARGB_8888)
    val canvas = android.graphics.Canvas(bitmap)
    val paint = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG).apply {
        color = android.graphics.Color.rgb(229, 246, 242)
        strokeWidth = 3.5f
        strokeCap = android.graphics.Paint.Cap.ROUND
    }
    canvas.drawRoundRect(1f, 1f, 63f, 63f, 15f, 15f, paint)
    paint.color = android.graphics.Color.rgb(26, 80, 77)
    paint.style = android.graphics.Paint.Style.STROKE
    when (type) {
        DeviceType.WINDOWS_CEMU -> {
            canvas.drawRoundRect(11f, 15f, 53f, 42f, 3f, 3f, paint)
            canvas.drawLine(32f, 43f, 32f, 51f, paint)
            canvas.drawLine(23f, 51f, 41f, 51f, paint)
        }
        DeviceType.WIIU_PLUGIN, DeviceType.WIIU_APP -> {
            canvas.drawRoundRect(8f, 20f, 56f, 46f, 7f, 7f, paint)
            canvas.drawRect(21f, 25f, 43f, 41f, paint)
            canvas.drawCircle(14f, 32f, 1.8f, paint)
            canvas.drawCircle(50f, 33f, 1.8f, paint)
        }
        DeviceType.ANDROID_CEMU, DeviceType.ANDROID_TABLET -> {
            val tablet = type == DeviceType.ANDROID_TABLET
            canvas.drawRoundRect(if (tablet) 13f else 19f, 10f, if (tablet) 51f else 45f, 54f, 5f, 5f, paint)
            canvas.drawLine(29f, 48f, 35f, 48f, paint)
        }
    }
    return bitmap
}

actual fun notifyAndroid(title: String, message: String, deviceType: DeviceType?) {
    val ctx = CremaAndroidContext.appContext() ?: return
    ConnectionNotificationController.showPlain(ctx, title, message, deviceType)
}

@android.annotation.SuppressLint("MissingPermission")
actual fun notifyArrivalVibration() {
    val ctx = CremaAndroidContext.appContext() ?: return
    runCatching {
        val vibrator = ctx.getSystemService(Context.VIBRATOR_SERVICE) as android.os.Vibrator
        if (vibrator.hasVibrator()) {
            vibrator.vibrate(
                android.os.VibrationEffect.createWaveform(longArrayOf(0, 200, 150, 200, 150, 200), -1)
            )
        }
    }
}

actual fun openStorageFolder(label: String, path: String): Boolean {
    val ctx = CremaAndroidContext.appContext() ?: return false

    // 0) Si el usuario ya definió una carpeta de destino, abrir exactamente esa.
    //     Si no se puede (p. ej. tarjeta extraída), se cae al intento por defecto.
    val configuredUri = getConfiguredStorageFolderUri()
    if (configuredUri != null) {
        val docUri = buildConfiguredRootDocumentUri(configuredUri)
        if (docUri != null && openDirectoryWithExplorer(ctx, docUri)) return true
    }

    // Asegura que la carpeta pública exista en Android 8-9 (se crea al descargar).
    if (android.os.Build.VERSION.SDK_INT < 29) {
        runCatching {
            java.io.File(
                android.os.Environment.getExternalStoragePublicDirectory(
                    android.os.Environment.DIRECTORY_DOWNLOADS
                ),
                "CremaCloud"
            ).mkdirs()
        }
    }

    // 1) Abrir directamente la carpeta pública de recibidos (Descargas/CremaCloud)
    //    o Descargas si aún no existe, con el gestor de archivos del sistema.
    val targetPath = "primary:" + android.os.Environment.DIRECTORY_DOWNLOADS +
        (if (publicReceivedFolderExists(ctx)) "/CremaCloud" else "")
    val targetUri = android.provider.DocumentsContract.buildDocumentUri(
        "com.android.externalstorage.documents",
        targetPath
    )
    return openDirectoryWithExplorer(ctx, targetUri)
}

private fun publicReceivedFolderExists(ctx: Context): Boolean {
    return runCatching {
        if (android.os.Build.VERSION.SDK_INT >= 29) {
            val projection = arrayOf(android.provider.MediaStore.Downloads._ID)
            val selection = "${android.provider.MediaStore.Downloads.RELATIVE_PATH} LIKE ?"
            val args = arrayOf("Download/CremaCloud/%")
            ctx.contentResolver.query(
                android.provider.MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                projection,
                selection,
                args,
                null
            )?.use { it.count > 0 } ?: false
        } else {
            val dir = java.io.File(
                android.os.Environment.getExternalStoragePublicDirectory(
                    android.os.Environment.DIRECTORY_DOWNLOADS
                ),
                "CremaCloud"
            )
            dir.isDirectory && (dir.listFiles()?.isNotEmpty() ?: false)
        }
    }.getOrDefault(false)
}

private fun buildConfiguredRootDocumentUri(configuredUri: String): android.net.Uri? {
    return runCatching {
        val treeUri = android.net.Uri.parse(configuredUri)
        val docId = android.provider.DocumentsContract.getTreeDocumentId(treeUri)
        android.provider.DocumentsContract.buildDocumentUriUsingTree(treeUri, docId)
    }.getOrNull()
}

/** Abre una carpeta directamente con el gestor de archivos del sistema. */
private fun openDirectoryWithExplorer(ctx: Context, docUri: android.net.Uri): Boolean {
    // Varios tipos MIME usados por los exploradores de archivos para carpetas.
    val folderTypes = listOf("vnd.android.document/directory", "resource/folder")
    val pm = ctx.packageManager
    val candidates = mutableListOf<android.content.Intent>()

    folderTypes.forEach { type ->
        val intent = android.content.Intent(android.content.Intent.ACTION_VIEW).apply {
            setDataAndType(docUri, type)
            addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        if (intent.resolveActivity(pm) != null) candidates += intent
    }

    // Paquetes conocidos de exploradores de archivos.
    listOf(
        "com.google.android.documentsui",
        "com.android.documentsui",
        "com.sec.android.app.myfiles"
    ).forEach { pkg ->
        folderTypes.forEach { type ->
            val intent = android.content.Intent(android.content.Intent.ACTION_VIEW).apply {
                setDataAndType(docUri, type)
                addFlags(android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
                setPackage(pkg)
            }
            if (intent.resolveActivity(pm) != null) candidates += intent
        }
    }

    candidates.forEach { intent ->
        intent.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
        val ok = runCatching { ctx.startActivity(intent); true }.getOrDefault(false)
        if (ok) return true
    }

    notifyAndroid(
        tr("android_open_folder_failed"),
        tr("android_open_folder_no_explorer")
    )
    return false
}

private const val STORAGE_FOLDER_URI_FILE = "storage_folder_uri.txt"
private const val STORAGE_FOLDER_LABEL_FILE = "storage_folder_label.txt"

object CremaStorageFolderBridge {
    @Volatile
    private var launchPicker: (((android.net.Uri?) -> Unit) -> Unit)? = null

    fun registerLauncher(launcher: ((android.net.Uri?) -> Unit) -> Unit) {
        launchPicker = launcher
    }

    internal fun request(onResult: (uri: String?, label: String?) -> Unit) {
        val picker = launchPicker
        if (picker == null) {
            onResult(null, null)
            return
        }
        picker { uri ->
            if (uri == null) {
                onResult(null, null)
            } else {
                val label = runCatching {
                    val treeDocId = android.provider.DocumentsContract.getTreeDocumentId(uri)
                    java.net.URLDecoder.decode(treeDocId.substringAfterLast(":"), "UTF-8")
                        .substringAfterLast('/')
                        .ifBlank { null }
                }.getOrNull() ?: uri.lastPathSegment?.substringAfterLast(":") ?: uri.toString()
                onResult(uri.toString(), label)
            }
        }
    }
}

actual fun pickStorageFolderForApp(onResult: (ok: Boolean, label: String?) -> Unit) {
    CremaStorageFolderBridge.request { uri, label ->
        if (uri == null) {
            onResult(false, null)
            return@request
        }
        val ctx = CremaAndroidContext.appContext()
        val accepted = ctx != null && runCatching {
            val tree = android.net.Uri.parse(uri)
            val flags = android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION or
                android.content.Intent.FLAG_GRANT_WRITE_URI_PERMISSION
            ctx.contentResolver.takePersistableUriPermission(tree, flags)
            val dir = File(CremaAndroidContext.storageRootPath())
            check(dir.isDirectory || dir.mkdirs())
            val savedUri = File(dir, STORAGE_FOLDER_URI_FILE)
            val marker = File(dir, "workspace_root_document.txt")
            if (!savedUri.isFile || savedUri.readText() != uri) {
                if (marker.isFile && !marker.delete()) error(tr("android_folder_update_failed"))
            }
            savedUri.writeText(uri)
            File(dir, STORAGE_FOLDER_LABEL_FILE).writeText(label ?: tr("android_authorized_folder"))
        }.isSuccess
        onResult(accepted, label.takeIf { accepted })
    }
}

actual fun getConfiguredStorageFolderLabel(): String? {
    return runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), STORAGE_FOLDER_LABEL_FILE)
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

internal fun getConfiguredStorageFolderUri(): String? {
    return runCatching {
        val f = File(CremaAndroidContext.storageRootPath(), STORAGE_FOLDER_URI_FILE)
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun deleteSavedFile(path: String): Boolean {
    // En Android 10+ los archivos descargados se guardan como URIs content://
    // (MediaStore o SAF); File(path).delete() no puede borrarlos.
    if (path.startsWith("content://")) {
        val ctx = CremaAndroidContext.appContext() ?: return false
        val uri = android.net.Uri.parse(path)
        val viaDocuments = runCatching {
            android.provider.DocumentsContract.deleteDocument(ctx.contentResolver, uri)
        }.getOrDefault(false)
        if (viaDocuments) return true
        return runCatching {
            ctx.contentResolver.delete(uri, null, null) > 0
        }.getOrDefault(false)
    }
    return runCatching { java.io.File(path).delete() }.getOrDefault(false)
}

private const val LOCAL_FIRST_RUN_CONFIRMATION = "creamcloud-local-setup-v1"

internal actual fun needsLocalFirstRunConfirmation(): Boolean {
    val context = CremaAndroidContext.appContext() ?: return false
    if (File(context.noBackupFilesDir, LOCAL_FIRST_RUN_CONFIRMATION).isFile) return false
    val info = runCatching { context.packageManager.getPackageInfo(context.packageName, 0) }.getOrNull()
        ?: return false
    // Android may restore preferences on an install with no local document grant.
    // A real package update keeps the pre-existing behavior for installations in use.
    return info.firstInstallTime == info.lastUpdateTime
}

internal actual fun markLocalFirstRunConfirmed() {
    val context = checkNotNull(CremaAndroidContext.appContext())
    val marker = File(context.noBackupFilesDir, LOCAL_FIRST_RUN_CONFIRMATION)
    check(marker.isFile || marker.createNewFile()) { tr("android_setup_confirmation_failed") }
}

internal actual fun firstRunStoragePath(): String? = getConfiguredStorageFolderLabel()?.let {
    if (it.equals("CreamCloud", true) || it.endsWith("/CreamCloud")) it else "$it/CreamCloud"
}

internal actual suspend fun prepareFirstRunStorage(): String =
    kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
        val ctx = checkNotNull(CremaAndroidContext.appContext())
        val tree = android.net.Uri.parse(checkNotNull(getConfiguredStorageFolderUri()) { tr("android_choose_folder") })
        check(ctx.contentResolver.persistedUriPermissions.any { it.uri == tree && it.isReadPermission && it.isWritePermission }) {
            tr("android_reauthorize_folder")
        }
        val label = checkNotNull(firstRunStoragePath())
        val id = com.cremacloud.testtransfer.prepareAndroidWorkspace(ctx, tree, label.equals("CreamCloud", true))
        val dir = File(CremaAndroidContext.storageRootPath())
        File(dir, "workspace_root_document.txt").writeText(id)
        File(dir, STORAGE_FOLDER_LABEL_FILE).writeText(label)
        label
    }

internal fun configuredWorkspaceDocumentId(): String? = runCatching {
    File(CremaAndroidContext.storageRootPath(), "workspace_root_document.txt").takeIf { it.isFile }?.readText()?.trim()?.ifBlank { null }
}.getOrNull()
