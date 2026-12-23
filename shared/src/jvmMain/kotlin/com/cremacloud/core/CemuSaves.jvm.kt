package com.cremacloud.core

import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.toComposeImageBitmap
import java.awt.image.BufferedImage
import java.io.ByteArrayOutputStream
import java.io.File
import javax.imageio.ImageIO
import javax.swing.filechooser.FileSystemView
import java.nio.file.Files
import javax.swing.JFileChooser

internal actual fun chooseCemuFolder(onResult: (String?) -> Unit) {
    val chooser = JFileChooser().apply {
        dialogTitle = tr("desktop_cemu_select")
        fileSelectionMode = JFileChooser.DIRECTORIES_ONLY
    }
    onResult(if (chooser.showOpenDialog(null) == JFileChooser.APPROVE_OPTION) chooser.selectedFile.absolutePath else null)
}

internal actual fun resolveCemuEntry(path: String, emulator: WiiUEmulator): CemuEntry? {
    val folder = File(path).takeIf { it.isDirectory } ?: return null
    val configured = configuredMlc(folder)?.takeIf { it.resolve("usr/save").isDirectory || it.resolve("usr/title").isDirectory }
    return LocalCemuEntry(configured ?: folder)
}

private fun configuredMlc(folder: File): File? {
    val setting = cemuXmlValue(LocalCemuEntry(folder.resolve("settings.xml")), "mlc_path") ?: return null
    val path = File(setting)
    return if (path.isAbsolute) path else folder.resolve(setting)
}

private fun cemuExecutables(): List<File> = runCatching {
    ProcessHandle.allProcesses().use { processes ->
        processes.map { it.info().command().orElse("") }.filter {
            File(it).name.equals("cemu.exe", true) || File(it).name.equals("cemu", true)
        }.map(::File).toList()
    }
}.getOrDefault(emptyList())

internal actual fun onlineCacheRoot(): java.io.File? = null

internal actual fun isCemuRunning(): Boolean = cemuExecutables().isNotEmpty()

internal actual fun cemuCandidates(emulator: WiiUEmulator): List<String> {
    val home = File(System.getProperty("user.home"))
    val roots = buildList {
        addAll(cemuExecutables().mapNotNull { it.parentFile })
        for (key in listOf("APPDATA", "LOCALAPPDATA", "ProgramFiles", "ProgramFiles(x86)")) {
            System.getenv(key)?.let { add(File(it, "Cemu")) }
        }
        for (base in listOf(home, home.resolve("Desktop"), home.resolve("Downloads"), home.resolve("Documents"),
            File("C:/"), File("D:/"))) {
            add(base.resolve("Cemu"))
            if (base != home && base.parentFile == home) {
                addAll(base.listFiles().orEmpty().filter {
                    it.isDirectory && it.name.startsWith("cemu", true) && !Files.isSymbolicLink(it.toPath())
                }.take(24))
            }
        }
    }
    return roots.distinct().filter { it.isDirectory }.map { it.absolutePath }
}

internal actual fun emulatorOptions() = listOf(WiiUEmulator.CEMU)
internal actual fun isEmulatorInstalled(emulator: WiiUEmulator) = cemuCandidates(emulator).isNotEmpty()


internal actual fun emulatorAppIcon(emulator: WiiUEmulator, install: CemuInstall?): ImageBitmap? = runCatching {
    if (emulator != WiiUEmulator.CEMU) return null
    val local = install?.location?.let(::File)
    val executables = cemuExecutables() + listOfNotNull(local, local?.parentFile).map { it.resolve("Cemu.exe") } +
        cemuCandidates(emulator).map { File(it, "Cemu.exe") }
    val executable = executables.firstOrNull { it.isFile } ?: return null
    val icon = FileSystemView.getFileSystemView().getSystemIcon(executable, 72, 72) ?: return null
    val image = BufferedImage(icon.iconWidth, icon.iconHeight, BufferedImage.TYPE_INT_ARGB)
    val graphics = image.createGraphics()
    try { icon.paintIcon(null, graphics, 0, 0) } finally { graphics.dispose() }
    val bytes = ByteArrayOutputStream().also { ImageIO.write(image, "png", it) }.toByteArray()
    org.jetbrains.skia.Image.makeFromEncoded(bytes).toComposeImageBitmap()
}.getOrNull()
