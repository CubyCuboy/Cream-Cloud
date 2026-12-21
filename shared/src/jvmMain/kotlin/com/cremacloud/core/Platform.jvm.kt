package com.cremacloud.core

import androidx.compose.runtime.Composable
import com.cremacloud.network.EmbeddedLocalServer
import com.cremacloud.testtransfer.TestTransferServerStore
import com.cremacloud.testtransfer.TransferHistory
import com.cremacloud.network.HttpLocalClient
import com.cremacloud.network.NetworkHelpers
import java.awt.Desktop
import java.awt.SystemTray
import java.awt.TrayIcon
import java.awt.image.BufferedImage
import java.io.File
import java.net.InetAddress
import javax.swing.SwingUtilities

private fun ensureDataFolder(): File {
    val dir = File(System.getProperty("user.home"), "CremaCloudServer")
    if (!dir.exists()) {
        val created = dir.mkdirs()
        if (!created) {
            showDesktopNotification(
                "Error",
                "No se pudo crear la carpeta de datos: ${dir.absolutePath}",
                null
            )
        }
    }
    return dir
}

actual fun getPlatformInfo(): PlatformInfo {
    val hostName = runCatching { InetAddress.getLocalHost().hostName }.getOrDefault("PC-Windows")
    val storageDir = File(System.getProperty("user.home"), "CremaCloudServer").absolutePath
    return PlatformInfo(
        osDisplayName = "${System.getProperty("os.name")} (JVM ${System.getProperty("java.version")})",
        defaultDeviceName = hostName,
        deviceType = DeviceType.WINDOWS_CEMU,
        defaultStorageRoot = storageDir
    )
}

actual fun getLocalLanAddresses(): List<String> = NetworkHelpers.enumerateLocalLanIpv4Addresses()

actual fun createLocalServerEngine(): LocalServerEngine =
    EmbeddedLocalServer(TestTransferServerStore(recordHistory = TransferHistory::recordOnServer))

actual fun createLocalClientTransport(): LocalClientTransport = HttpLocalClient()

actual fun currentIsoTimestamp(): String = NetworkHelpers.currentIsoUtc()

actual fun loadPersistedDeviceName(): String? {
    return runCatching {
        val f = File(System.getProperty("user.home"), "CremaCloudServer/device_name.txt")
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun persistDeviceName(name: String) {
    runCatching {
        val dir = ensureDataFolder()
        File(dir, "device_name.txt").writeText(name.trim())
    }
}

actual fun loadPersistedStartupDestination(): String? {
    return runCatching {
        val f = File(System.getProperty("user.home"), "CremaCloudServer/startup_destination.txt")
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun persistStartupDestination(value: String) {
    runCatching {
        val dir = ensureDataFolder()
        File(dir, "startup_destination.txt").writeText(value.trim())
    }
}

actual fun updateConnectionNotification(info: ConnectionNotificationInfo?) = Unit

actual fun setConnectionCloseHandler(handler: (() -> Unit)?) = Unit

private object DesktopTrayNotifier {
    private var trayIcon: TrayIcon? = null
    @Volatile
    private var clickHandler: (() -> Unit)? = null

    fun show(title: String, message: String, onClick: (() -> Unit)?) {
        if (!SystemTray.isSupported()) return
        if (trayIcon == null) {
            val img = BufferedImage(16, 16, BufferedImage.TYPE_INT_ARGB)
            val icon = TrayIcon(img, "Crema Cloud")
            icon.isImageAutoSize = true
            icon.addActionListener {
                val h = clickHandler
                if (h != null) SwingUtilities.invokeLater { runCatching { h() } }
            }
            runCatching { SystemTray.getSystemTray().add(icon) }.onSuccess { trayIcon = icon }
        }
        val icon = trayIcon ?: return
        clickHandler = onClick
        icon.displayMessage(title, message, TrayIcon.MessageType.INFO)
    }
}

actual fun showDesktopNotification(title: String, message: String, onClick: (() -> Unit)?) {
    DesktopTrayNotifier.show(title, message, onClick)
}

actual fun notifyAndroid(title: String, message: String, deviceType: DeviceType?) = Unit

actual fun notifyArrivalVibration() = Unit

actual fun openStorageFolder(label: String, path: String): Boolean {
    // Si el usuario eligió una carpeta de destino, abrir exactamente esa.
    val target = configuredStorageFolderPathJvm() ?: path
    return runCatching {
        val dir = File(target).apply { mkdirs() }
        // Prefer Desktop API when available
        if (Desktop.isDesktopSupported()) {
            Desktop.getDesktop().open(dir)
            return@runCatching true
        }
        // Fallback for Windows without Desktop support
        val explorerCmd = "explorer \"${dir.absolutePath}\""
        val proc = ProcessBuilder("cmd", "/c", explorerCmd)
            .inheritIO()
            .start()
        proc.waitFor(5, java.util.concurrent.TimeUnit.SECONDS)
        true
    }.getOrDefault(false)
}

actual fun deleteSavedFile(path: String): Boolean = runCatching { File(path).delete() }.getOrDefault(false)

actual fun loadPersistedUiMode(): String? {
    return runCatching {
        val f = File(System.getProperty("user.home"), "CremaCloudServer/ui_mode.txt")
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

actual fun persistUiMode(value: String) {
    runCatching {
        val dir = ensureDataFolder()
        File(dir, "ui_mode.txt").writeText(value.trim())
    }
}

actual fun loadPersistedReceiveAlways(): Boolean {
    return runCatching {
        val f = File(System.getProperty("user.home"), "CremaCloudServer/receive_always.txt")
        f.isFile && f.readText().trim() == "1"
    }.getOrDefault(false)
}

actual fun persistReceiveAlways(value: Boolean) {
    runCatching {
        val dir = ensureDataFolder()
        File(dir, "receive_always.txt").writeText(if (value) "1" else "0")
    }
}

actual fun loadPersistedHiddenHistoryIds(): List<String> {
    return runCatching {
        val f = File(System.getProperty("user.home"), "CremaCloudServer/hidden_history_ids.txt")
        if (f.isFile) f.readLines().map { it.trim() }.filter { it.isNotEmpty() } else emptyList()
    }.getOrDefault(emptyList())
}

actual fun persistHiddenHistoryIds(ids: List<String>) {
    runCatching {
        val dir = ensureDataFolder()
        File(dir, "hidden_history_ids.txt").writeText(ids.distinct().joinToString("\n"))
    }
}

@Composable
actual fun PlatformBackHandler(enabled: Boolean, onBack: () -> Unit) {
    // No back button on desktop platforms.
}

actual fun startBackgroundService() = Unit
actual fun stopBackgroundService() = Unit

private const val CONFIGURED_FOLDER_FILE = "configured_folder.txt"

/** Ruta persistida de la carpeta de destino elegida por el usuario (escritorio). */
fun configuredStorageFolderPathJvm(): String? {
    return runCatching {
        val f = File(System.getProperty("user.home"), "CremaCloudServer/$CONFIGURED_FOLDER_FILE")
        if (f.isFile) f.readText().trim().ifBlank { null } else null
    }.getOrNull()
}

/** Selector de carpeta (escritorio): persiste la ruta elegida. */
actual fun pickStorageFolderForApp(onResult: (ok: Boolean, label: String?) -> Unit) {
    try {
        val chooser = javax.swing.JFileChooser().apply {
            fileSelectionMode = javax.swing.JFileChooser.DIRECTORIES_ONLY
            dialogTitle = "Selecciona carpeta de almacenamiento para CremaCloud"
        }
        val result = chooser.showOpenDialog(null)
        if (result == javax.swing.JFileChooser.APPROVE_OPTION) {
            val dir = chooser.selectedFile
            val saved = runCatching {
                val f = File(ensureDataFolder(), CONFIGURED_FOLDER_FILE)
                f.writeText(dir.absolutePath)
                true
            }.getOrDefault(false)
            onResult(saved, dir.name.ifBlank { dir.absolutePath })
        } else {
            onResult(false, null)
        }
    } catch (e: Exception) {
        onResult(false, null)
    }
}

actual fun getConfiguredStorageFolderLabel(): String? {
    val path = configuredStorageFolderPathJvm() ?: return null
    return File(path).name.ifBlank { path }
}

private fun defaultWorkspaceParent(): File {
    val fallback = File(System.getProperty("user.home"), "Documents")
    if (!System.getProperty("os.name", "").startsWith("Windows", ignoreCase = true)) return fallback
    // Use the system Documents location, including a redirected folder, without opening a chooser.
    return runCatching { javax.swing.filechooser.FileSystemView.getFileSystemView().defaultDirectory }
        .getOrNull()?.takeIf { it.isAbsolute } ?: fallback
}

internal actual fun needsLocalFirstRunConfirmation(): Boolean = false
internal actual fun markLocalFirstRunConfirmed() = Unit

internal actual fun firstRunStoragePath(): String? {
    val base = configuredStorageFolderPathJvm()?.let(::File)
        ?: defaultWorkspaceParent()
    return (if (base.name.equals("CreamCloud", true)) base else base.resolve("CreamCloud")).absolutePath
}

internal actual suspend fun prepareFirstRunStorage(): String =
    kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
        val root = File(checkNotNull(firstRunStoragePath()))
        fun ensure(dir: File) = check(dir.isDirectory || dir.mkdirs() || dir.isDirectory) {
            "No se pudo preparar la carpeta ${dir.name}."
        }
        ensure(root)
        listOf("Recibidos", "Enviados", "Saves", "Cuentas", "Multimedia").forEach { ensure(root.resolve(it)) }
        File(ensureDataFolder(), CONFIGURED_FOLDER_FILE).writeText(root.absolutePath)
        root.absolutePath
    }
