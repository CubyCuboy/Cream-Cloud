package com.cremacloud.core

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.withContext
import java.io.File
import java.util.concurrent.TimeUnit

class DesktopAdbUsbBridge : UsbBridge {
    private val _state = MutableStateFlow(
        UsbBridgeState(
            isSupported = true,
            statusMessage = "Conecta tu Android por cable USB (Depuración USB activa) y pulsa 'Detectar USB'."
        )
    )
    override val state: StateFlow<UsbBridgeState> = _state.asStateFlow()

    override suspend fun refreshDevices() = withContext(Dispatchers.IO) {
        _state.update { it.copy(isBusy = true) }
        val adbExe = findAdbExecutable()
        if (adbExe == null) {
            _state.value = UsbBridgeState(
                isSupported = true,
                adbAvailable = false,
                adbPath = null,
                statusMessage = "No se encontró adb.exe. Asegúrate de tener Android SDK Platform-Tools instalado.",
                isBusy = false
            )
            return@withContext
        }

        val result = runAdb(adbExe, listOf("devices", "-l"))
        if (result.exitCode != 0) {
            _state.update {
                it.copy(
                    adbAvailable = true,
                    adbPath = adbExe,
                    devices = emptyList(),
                    statusMessage = "Error ejecutando adb: ${result.output}",
                    isBusy = false
                )
            }
            return@withContext
        }

        val parsed = parseAdbDevices(result.output)
        val summary = when {
            parsed.isEmpty() -> "No hay dispositivos Android conectados por USB."
            parsed.any { it.state == "unauthorized" } ->
                "Dispositivo detectado sin autorización: acepta el diálogo '¿Permitir depuración USB?' en el celular."
            else -> "Detectado(s) ${parsed.size} dispositivo(s) Android por USB."
        }
        _state.update {
            it.copy(
                adbAvailable = true,
                adbPath = adbExe,
                devices = parsed,
                statusMessage = summary,
                isBusy = false
            )
        }
    }

    override suspend fun setupReverseTunnel(serial: String, port: Int, devicePort: Int): Result<String> =
        withContext(Dispatchers.IO) {
            val adbExe = findAdbExecutable()
                ?: return@withContext Result.failure(IllegalStateException("No se encontró adb.exe"))
            _state.update { it.copy(isBusy = true) }
            val res = runAdb(adbExe, listOf("-s", serial, "reverse", "tcp:$devicePort", "tcp:$port"))
            if (res.exitCode == 0) {
                val msg = "Túnel USB activo (Android → PC): en Android usa 127.0.0.1:$devicePort"
                _state.update {
                    it.copy(
                        activeReversePort = devicePort,
                        activeReverseSerial = serial,
                        statusMessage = msg,
                        isBusy = false
                    )
                }
                Result.success(msg)
            } else {
                val err = "Falló adb reverse: ${res.output}"
                _state.update { it.copy(statusMessage = err, isBusy = false) }
                Result.failure(IllegalStateException(err))
            }
        }

    override suspend fun setupForwardTunnel(
        serial: String,
        localPort: Int,
        remotePort: Int
    ): Result<String> = withContext(Dispatchers.IO) {
        val adbExe = findAdbExecutable()
            ?: return@withContext Result.failure(IllegalStateException("No se encontró adb.exe"))
        _state.update { it.copy(isBusy = true) }
        val res = runAdb(adbExe, listOf("-s", serial, "forward", "tcp:$localPort", "tcp:$remotePort"))
        if (res.exitCode == 0) {
            val msg = "Túnel USB activo (PC → Android): conecta PC a 127.0.0.1:$localPort (reenvía al puerto $remotePort de Android)"
            _state.update {
                it.copy(
                    activeForwardLocalPort = localPort,
                    activeForwardSerial = serial,
                    activeForwardRemotePort = remotePort,
                    statusMessage = msg,
                    isBusy = false
                )
            }
            Result.success(msg)
        } else {
            val err = "Falló adb forward: ${res.output}"
            _state.update { it.copy(statusMessage = err, isBusy = false) }
            Result.failure(IllegalStateException(err))
        }
    }

    override suspend fun clearTunnels(serial: String): Result<String> = withContext(Dispatchers.IO) {
        val adbExe = findAdbExecutable()
            ?: return@withContext Result.failure(IllegalStateException("No se encontró adb.exe"))
        _state.update { it.copy(isBusy = true) }
        val before = _state.value
        val reverse = before.activeReversePort.takeIf { before.activeReverseSerial == serial }
        val forward = before.activeForwardLocalPort.takeIf { before.activeForwardSerial == serial }
        if (reverse != null) runAdb(adbExe, listOf("-s", serial, "reverse", "--remove", "tcp:$reverse"))
        if (forward != null) runAdb(adbExe, listOf("-s", serial, "forward", "--remove", "tcp:$forward"))
        val msg = "Túneles USB cerrados."
        _state.update {
            val removeReverse = reverse != null && it.activeReverseSerial == serial && it.activeReversePort == reverse
            val removeForward = forward != null && it.activeForwardSerial == serial && it.activeForwardLocalPort == forward
            it.copy(
                activeReversePort = it.activeReversePort.takeUnless { removeReverse },
                activeReverseSerial = it.activeReverseSerial.takeUnless { removeReverse },
                activeForwardLocalPort = it.activeForwardLocalPort.takeUnless { removeForward },
                activeForwardRemotePort = it.activeForwardRemotePort.takeUnless { removeForward },
                activeForwardSerial = it.activeForwardSerial.takeUnless { removeForward },
                statusMessage = msg, isBusy = false
            )
        }
        Result.success(msg)
    }

    internal fun parseAdbDevices(rawOutput: String): List<UsbDeviceInfo> {
        return rawOutput.lineSequence()
            .map { it.trim() }
            .filter { it.isNotEmpty() && !it.startsWith("List of devices") && !it.startsWith("*") }
            .mapNotNull { line ->
                val parts = line.split(Regex("\\s+"))
                if (parts.size < 2) return@mapNotNull null
                val serial = parts[0]
                val state = parts[1]
                val modelToken = parts.firstOrNull { it.startsWith("model:") }?.removePrefix("model:")
                val desc = modelToken ?: parts.drop(2).joinToString(" ").ifEmpty { serial }
                UsbDeviceInfo(serial = serial, state = state, description = desc)
            }
            .toList()
    }

    private fun findAdbExecutable(): String? {
        val isWin = System.getProperty("os.name").orEmpty().contains("Windows", ignoreCase = true)
        val exeName = if (isWin) "adb.exe" else "adb"
        val candidates = mutableListOf<File>()

        listOf("ANDROID_HOME", "ANDROID_SDK_ROOT").forEach { envKey ->
            System.getenv(envKey)?.takeIf { it.isNotBlank() }?.let { sdk ->
                candidates.add(File(sdk, "platform-tools/$exeName"))
            }
        }
        val localProps = File("local.properties")
        if (localProps.isFile) {
            localProps.readLines().firstOrNull { it.trim().startsWith("sdk.dir=") }?.let { line ->
                val rawSdk = line.substringAfter("sdk.dir=").trim()
                    .replace("\\\\", "\\")
                    .replace("\\:", ":")
                candidates.add(File(rawSdk, "platform-tools/$exeName"))
            }
        }
        System.getenv("LOCALAPPDATA")?.let { localAppData ->
            candidates.add(File(localAppData, "Android/Sdk/platform-tools/$exeName"))
        }
        System.getProperty("user.home")?.let { home ->
            candidates.add(File(home, "AppData/Local/Android/Sdk/platform-tools/$exeName"))
            candidates.add(File(home, "Library/Android/sdk/platform-tools/$exeName"))
            candidates.add(File(home, "Android/Sdk/platform-tools/$exeName"))
        }

        candidates.firstOrNull { it.isFile }?.let { return it.absolutePath }

        // Fallback to PATH
        val pathEnv = System.getenv("PATH").orEmpty()
        for (dir in pathEnv.split(File.pathSeparatorChar)) {
            if (dir.isBlank()) continue
            val f = File(dir, exeName)
            if (f.isFile) return f.absolutePath
        }
        return null
    }

    private data class CommandOutput(val exitCode: Int, val output: String)

    private fun runAdb(adbPath: String, args: List<String>): CommandOutput {
        return try {
            val process = ProcessBuilder(listOf(adbPath) + args)
                .redirectErrorStream(true)
                .start()
            val finished = process.waitFor(5, TimeUnit.SECONDS)
            if (!finished) {
                process.destroyForcibly()
                return CommandOutput(-1, "Timeout ejecutando adb ${args.joinToString(" ")}")
            }
            val text = process.inputStream.bufferedReader().readText().trim()
            CommandOutput(process.exitValue(), text)
        } catch (t: Throwable) {
            CommandOutput(-1, t.message ?: t::class.simpleName ?: "Error")
        }
    }
}

actual fun createUsbBridge(): UsbBridge? = DesktopAdbUsbBridge()
