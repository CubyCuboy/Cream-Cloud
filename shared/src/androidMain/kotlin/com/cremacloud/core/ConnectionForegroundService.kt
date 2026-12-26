package com.cremacloud.core

import android.app.Notification
import android.app.PendingIntent
import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.compose.runtime.snapshotFlow
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import com.cremacloud.testtransfer.OutboxFileSummary
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.Job
import kotlinx.coroutines.cancel
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.collect
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch

/**
 * Servicio en primer plano que mantiene vivo el proceso mientras hay una conexión
 * establecida (o el servidor local activo). Así, al cerrar la app, el motor del
 * servidor (SharedServerBridge.engine) sigue en segundo plano recibiendo archivos.
 *
 * Además, consulta periódicamente el "outbox" del destino para avisar con una
 * notificación cuando llega un archivo pendiente aunque la app esté en segundo plano.
 */
class ConnectionForegroundService : Service() {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private var pollJob: Job? = null
    private var localizationJob: Job? = null
    private val seenPendingIds = java.util.concurrent.ConcurrentHashMap.newKeySet<String>()

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        // Android can restart a sticky service without launching the Activity.
        // Publish a safe foreground notification immediately; localized resources
        // are loaded asynchronously and the notification is refreshed afterwards.
        if (CremaAndroidContext.appContext() == null) CremaAndroidContext.init(applicationContext)
        startForegroundCompat()
        if (localizationJob?.isActive != true) localizationJob = scope.launch(Dispatchers.Main.immediate) {
            AppLocalization.initialize()
            snapshotFlow { AppLocalization.startup to AppLocalization.language }.collect { (startup, _) ->
                if (startup == LocalizationStartup.READY) {
                    ensurePendingChannel()
                    startForegroundCompat()
                    ConnectionNotificationController.refreshLast(applicationContext)
                }
            }
        }
        if (pollJob?.isActive != true) pollJob = scope.launch {
            AppLocalization.initialize()
            pollPendingFiles()
        }
        return START_STICKY
    }

    override fun onTaskRemoved(rootIntent: Intent?) {
        ConnectionNotificationController.clearTransfers(this)
        super.onTaskRemoved(rootIntent)
    }

    override fun onDestroy() {
        scope.cancel()
        super.onDestroy()
    }

    private fun startForegroundCompat() {
        val notification = buildBackgroundNotification()
        if (Build.VERSION.SDK_INT >= 29) {
            ServiceCompat.startForeground(
                this,
                NOTIFICATION_ID_BACKGROUND,
                notification,
                ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC
            )
        } else {
            ServiceCompat.startForeground(this, NOTIFICATION_ID_BACKGROUND, notification, 0)
        }
    }

    private suspend fun pollPendingFiles() {
        var countedTarget="";var missed=0
        while (currentCoroutineContext().isActive) {
            val target = SharedServerBridge.lastTargetUrl
            if (target.isNotBlank()) {
                if(countedTarget!=target){countedTarget=target;missed=0}
                val status=runCatching { SharedServerBridge.testTransferClient.checkMutualVerification(target) }.getOrNull()
                if(status==null && ++missed<4){delay(1800);continue}
                if(status!=null)missed=0
                val verified=status?.mutualVerified==true && !status.closedByServer
                if (SharedServerBridge.lastTargetUrl != target) continue
                if (!verified) {
                    SharedServerBridge.lastTargetUrl = ""
                    ConnectionNotificationController.update(this, null)
                    if (!SharedServerBridge.engine.state.value.isRunning) {
                        stopSelf()
                        return
                    }
                    startForegroundCompat()
                    continue
                }
                runCatching { SharedServerBridge.testTransferClient.listOutbox(target) }
                    .onSuccess { items ->
                        val fresh = items.filter { it.id !in seenPendingIds }
                        fresh.forEach { item ->
                            seenPendingIds.add(item.id)
                            notifyPendingFile(item)
                        }
                        if (items.isEmpty()) seenPendingIds.clear()
                    }
            }
            delay(6000)
        }
    }

    private fun localized(key: String, fallback: String, vararg args: Any?): String =
        if (AppLocalization.startup == LocalizationStartup.READY) tr(key, *args) else fallback

    private fun appLabel(): String = applicationInfo.loadLabel(packageManager).toString()

    private fun notifyPendingFile(item: OutboxFileSummary) {
        ensurePendingChannel()
        val size = formatPendingSize(item.sizeBytes)
        val fallback = "${item.filename} ($size)"
        val launch = packageManager.getLaunchIntentForPackage(packageName)
        val contentPi = launch?.let {
            PendingIntent.getActivity(
                this,
                0,
                it,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
            )
        }
        val notification = NotificationCompat.Builder(this, PENDING_CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(localized("android_pending_file_title", appLabel()))
            .setContentText(localized("android_pending_file_text", fallback, item.filename, size))
            .setStyle(NotificationCompat.BigTextStyle().bigText(localized("android_pending_file_expanded", fallback, item.filename, size)))
            .setAutoCancel(true)
            .setCategory(NotificationCompat.CATEGORY_STATUS)
            .apply { if (contentPi != null) setContentIntent(contentPi) }
            .build()
        val nm = getSystemService(NOTIFICATION_SERVICE) as android.app.NotificationManager
        nm.notify(ConnectionNotificationController.TRANSFER_TAG, item.id.hashCode() and 0x7fffffff, notification)
    }

    private fun buildBackgroundNotification(): Notification {
        ensureBackgroundChannel()
        val launch = packageManager.getLaunchIntentForPackage(packageName)
        val contentPi = launch?.let {
            PendingIntent.getActivity(
                this,
                1,
                it,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
            )
        }
        return NotificationCompat.Builder(this, CHANNEL_ID_BACKGROUND)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(localized("android_app_brand", appLabel()))
            .setContentText(
                SharedServerBridge.lastTargetUrl.takeIf { it.isNotBlank() }
                    ?.let { localized("android_background_active", it, it) } ?: localized("android_local_server_ready", appLabel())
            )
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setCategory(NotificationCompat.CATEGORY_SERVICE)
            .apply { if (contentPi != null) setContentIntent(contentPi) }
            .build()
    }

    private fun ensurePendingChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(NOTIFICATION_SERVICE) as android.app.NotificationManager
            val channel = android.app.NotificationChannel(
                PENDING_CHANNEL_ID,
                localized("android_pending_channel_name", appLabel()),
                android.app.NotificationManager.IMPORTANCE_HIGH
            ).apply {
                description = localized("android_pending_channel_description", "")
            }
            nm.createNotificationChannel(channel)
        }
    }

    private fun ensureBackgroundChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(NOTIFICATION_SERVICE) as android.app.NotificationManager
            val channel = android.app.NotificationChannel(
                CHANNEL_ID_BACKGROUND,
                localized("android_background_channel_name", appLabel()),
                android.app.NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = localized("android_background_channel_description", "")
                setShowBadge(false)
            }
            nm.createNotificationChannel(channel)
        }
    }

    private fun formatPendingSize(bytes: Int): String {
        return when {
            bytes < 1024 -> "$bytes B"
            bytes < 1024 * 1024 -> "${bytes / 1024} KB"
            else -> "${bytes / (1024 * 1024)} MB"
        }
    }

    companion object {
        const val PENDING_CHANNEL_ID = "crema_pending_files"
        const val CHANNEL_ID_BACKGROUND = "crema_background_service"
        const val NOTIFICATION_ID_BACKGROUND = 1002
    }
}
