package com.cremacloud.core

import androidx.compose.runtime.Composable

data class PlatformInfo(
    val osDisplayName: String,
    val defaultDeviceName: String,
    val deviceType: DeviceType,
    val defaultStorageRoot: String
)

data class ConnectionNotificationInfo(
    val visible: Boolean,
    val transportLabel: String,
    val targetAddress: String,
    val verified: Boolean,
    val serverLabel: String?,
    val deviceModelLabel: String
)

expect fun getPlatformInfo(): PlatformInfo
expect fun getLocalLanAddresses(): List<String>
expect fun createLocalServerEngine(): LocalServerEngine
expect fun createLocalClientTransport(): LocalClientTransport
expect fun currentIsoTimestamp(): String
expect fun loadPersistedDeviceName(): String?
expect fun persistDeviceName(name: String)
expect fun loadPersistedStartupDestination(): String?
expect fun persistStartupDestination(value: String)

expect fun updateConnectionNotification(info: ConnectionNotificationInfo?)
expect fun setConnectionCloseHandler(handler: (() -> Unit)?)
expect fun showDesktopNotification(title: String, message: String, onClick: (() -> Unit)?)
expect fun notifyAndroid(title: String, message: String, deviceType: DeviceType? = null)
expect fun notifyArrivalVibration()
expect fun openStorageFolder(label: String, path: String): Boolean
expect fun deleteSavedFile(path: String): Boolean
expect fun loadPersistedUiMode(): String?
expect fun persistUiMode(value: String)
expect fun loadPersistedReceiveAlways(): Boolean
expect fun persistReceiveAlways(value: Boolean)

expect fun loadPersistedHiddenHistoryIds(): List<String>
expect fun persistHiddenHistoryIds(ids: List<String>)

@Composable
expect fun PlatformBackHandler(enabled: Boolean, onBack: () -> Unit)

expect fun startBackgroundService()
expect fun stopBackgroundService()

expect fun pickStorageFolderForApp(onResult: (ok: Boolean, label: String?) -> Unit)
expect fun getConfiguredStorageFolderLabel(): String?
internal expect fun firstRunStoragePath(): String?
internal expect fun needsLocalFirstRunConfirmation(): Boolean
internal expect fun markLocalFirstRunConfirmed()
internal expect suspend fun prepareFirstRunStorage(): String
