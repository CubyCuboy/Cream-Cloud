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
                "Estado de conexión",
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = "Muestra por dónde está conectado Crema Cloud y permite cerrar la conexión."
                setShowBadge(false)
            }
            nm.createNotificationChannel(channel)
        }
    }

    fun showPlain(context: Context, title: String, message: String) {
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
        nm.notify((System.currentTimeMillis() % 10000).toInt(), builder.build())
    }

    fun update(context: Context, info: ConnectionNotificationInfo?) {
        lastInfo = info
        val nm = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        ensureChannel(context)
        if (info == null || !info.visible) {
            nm.cancel(NOTIFICATION_ID)
            return
        }
        if (Build.VERSION.SDK_INT >= 33 &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            return
        }

        val status = if (info.verified) "Conectado ✓" else "Sin conexión verificada"
        val server = info.serverLabel ?: info.targetAddress.ifBlank { "—" }
        val contentText = "$status · ${info.transportLabel} · destino: $server"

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
            .setContentTitle("Crema Cloud — ${info.transportLabel}")
            .setContentText(contentText)
            .setStyle(NotificationCompat.BigTextStyle().bigText(contentText))
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setCategory(NotificationCompat.CATEGORY_STATUS)
            .addAction(0, "Cerrar conexión", closePi)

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

actual fun notifyAndroid(title: String, message: String) {
    val ctx = CremaAndroidContext.appContext() ?: return
    ConnectionNotificationController.showPlain(ctx, title, message)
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
        "No se pudo abrir la carpeta",
        "No hay ninguna aplicación instalada que pueda abrir carpetas. Instala un explorador de archivos o usa el menú «Archivos» del sistema."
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
        if (ctx != null) {
            runCatching {
                ctx.contentResolver.takePersistableUriPermission(
                    android.net.Uri.parse(uri),
                    android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION or
                        android.content.Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                )
            }
            runCatching {
                val dir = File(CremaAndroidContext.storageRootPath())
                dir.mkdirs()
                File(dir, STORAGE_FOLDER_URI_FILE).writeText(uri)
                if (label != null) {
                    File(dir, STORAGE_FOLDER_LABEL_FILE).writeText(label)
                }
            }
        }
        onResult(true, label)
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
