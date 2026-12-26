package com.cremacloud.core

import kotlinx.coroutines.flow.StateFlow

data class UsbDeviceInfo(
    val serial: String,
    val state: String,
    val description: String
)

data class UsbBridgeState(
    val isSupported: Boolean = false,
    val adbAvailable: Boolean = false,
    val adbPath: String? = null,
    val devices: List<UsbDeviceInfo> = emptyList(),
    val activeReversePort: Int? = null,
    val activeReverseSerial: String? = null,
    val activeForwardSerial: String? = null,
    val activeForwardLocalPort: Int? = null,
    val activeForwardRemotePort: Int? = null,
    val statusMessage: String = tr("core_usb_uninitialized"),
    val isBusy: Boolean = false
)

interface UsbBridge {
    val state: StateFlow<UsbBridgeState>

    suspend fun refreshDevices()
    suspend fun setupReverseTunnel(serial: String, port: Int, devicePort: Int = port): Result<String>
    suspend fun setupForwardTunnel(serial: String, localPort: Int, remotePort: Int): Result<String>
    suspend fun clearTunnels(serial: String): Result<String>
}

expect fun createUsbBridge(): UsbBridge?

internal fun isPhysicalUsbSerial(serial: String): Boolean =
    serial.isNotBlank() && ':' !in serial && !serial.startsWith("emulator-", ignoreCase = true) &&
        !serial.contains("adb-tls", ignoreCase = true) && !serial.endsWith(".local", ignoreCase = true)

internal const val USB_PC_REVERSE_DEVICE_PORT = 18766
