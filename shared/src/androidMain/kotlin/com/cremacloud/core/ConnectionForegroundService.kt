package com.cremacloud.core

import android.app.Notification
import android.app.PendingIntent
import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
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
    private val seenPendingIds = java.util.concurrent.ConcurrentHashMap.newKeySet<String>()

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        startForegroundCompat()
        if (pollJob?.isActive != true) pollJob = scope.launch { pollPendingFiles() }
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
        while (currentCoroutineContext().isActive) {
            val target = SharedServerBridge.lastTargetUrl
            if (target.isNotBlank()) {
                val verified = runCatching {
                    SharedServerBridge.testTransferClient.checkMutualVerification(target).mutualVerified
                }.getOrDefault(false)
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

    private fun notifyPendingFile(item: OutboxFileSummary) {
        ensurePendingChannel()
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
            .setContentTitle("Archivo pendiente — Crema Cloud")
            .setContentText("${item.filename} · pendiente por aceptar (${formatPendingSize(item.sizeBytes)})")
            .setStyle(NotificationCompat.BigTextStyle().bigText("${item.filename} · pendiente por aceptar (${formatPendingSize(item.sizeBytes)}). Toca para abrir Enviar/Recibir."))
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
            .setContentTitle("Crema Cloud")
            .setContentText(
                SharedServerBridge.lastTargetUrl.takeIf { it.isNotBlank() }
                    ?.let { "Conexión activa en segundo plano · $it" } ?: "Servidor local disponible"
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
                "Archivos pendientes",
                android.app.NotificationManager.IMPORTANCE_HIGH
            ).apply {
                description = "Avisa cuando otro dispositivo te envía un archivo pendiente."
            }
            nm.createNotificationChannel(channel)
        }
    }

    private fun ensureBackgroundChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(NOTIFICATION_SERVICE) as android.app.NotificationManager
            val channel = android.app.NotificationChannel(
                CHANNEL_ID_BACKGROUND,
                "Servicio en segundo plano",
                android.app.NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = "Mantiene la conexión de Crema Cloud activa en segundo plano."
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
