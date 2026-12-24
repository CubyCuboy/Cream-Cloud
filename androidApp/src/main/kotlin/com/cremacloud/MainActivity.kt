package com.cremacloud

import com.cremacloud.core.tr
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.ui.tooling.preview.Preview
import androidx.core.view.WindowCompat
import com.cremacloud.core.CremaAndroidContext
import com.cremacloud.core.CremaStorageFolderBridge
import com.cremacloud.core.WorkspaceAudioPicker
import com.cremacloud.core.WorkspaceMusicTrack
import com.cremacloud.testtransfer.CremaAndroidFileBridge
import com.cremacloud.testtransfer.PickedTestFile

class MainActivity : ComponentActivity() {

    private var pendingFileCallback: ((PickedTestFile?) -> Unit)? = null
    private var pendingTreeCallback: ((Uri?) -> Unit)? = null
    private var pendingMusicCallback: ((WorkspaceMusicTrack?) -> Unit)? = null
    private val welcomeGeneration = mutableIntStateOf(0)
    private var hasStarted = false
    private var openingPicker = false
    private var skipWelcomeOnStart = false
    private var themeLightSurface: Boolean? = null
    private var bottomLightSurface: Boolean? = null

    override fun onStart() {
        super.onStart()
        if (hasStarted && !skipWelcomeOnStart) welcomeGeneration.intValue++
        hasStarted = true
        skipWelcomeOnStart = false
    }

    override fun onResume() {
        super.onResume()
        com.cremacloud.core.WorkspaceAudioLifecycle.foregroundChanged(true)
    }

    override fun onPause() {
        com.cremacloud.core.WorkspaceAudioLifecycle.foregroundChanged(false)
        super.onPause()
    }

    override fun onStop() {
        skipWelcomeOnStart = openingPicker || isChangingConfigurations
        super.onStop()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        outState.putInt("creamcloud_welcome_generation", welcomeGeneration.intValue)
        super.onSaveInstanceState(outState)
    }


    private val notifPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { _ ->
            openingPicker = false
            // La notificación de estado se re-crea en las recomposiciones de App().
            com.cremacloud.core.ConnectionNotificationController.refreshLast(applicationContext)
        }

    private val openDocumentLauncher =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
            openingPicker = false
            val callback = pendingFileCallback
            pendingFileCallback = null
            if (callback == null) return@registerForActivityResult
            if (uri == null) {
                callback(null)
                return@registerForActivityResult
            }
            val picked = readUriAsPickedFile(uri)
            callback(picked)
        }

    private val openMusicLauncher =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            openingPicker = false
            val callback = pendingMusicCallback
            pendingMusicCallback = null
            val result = uri?.let { chosen -> runCatching {
                contentResolver.takePersistableUriPermission(chosen, android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)
                val name = contentResolver.query(chosen, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
                    if (it.moveToFirst()) it.getString(0) else null
                } ?: tr("android_selected_music_track")
                WorkspaceMusicTrack(chosen.toString(), name)
            }.getOrNull() }
            callback?.invoke(result)
        }

    private val openTreeLauncher =
        registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri: Uri? ->
            openingPicker = false
            val callback = pendingTreeCallback
            pendingTreeCallback = null
            callback?.invoke(uri)
        }


    override fun onDestroy() {
        if (isFinishing) com.cremacloud.core.ConnectionNotificationController.clearTransfers(this)
        super.onDestroy()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        welcomeGeneration.intValue = savedInstanceState?.getInt("creamcloud_welcome_generation") ?: 0
        CremaAndroidContext.init(applicationContext)
        CremaAndroidFileBridge.registerPicker { callback ->
            pendingFileCallback = callback
            openingPicker = true
            openDocumentLauncher.launch(arrayOf("*/*"))
        }
        WorkspaceAudioPicker.register { callback ->
            pendingMusicCallback = callback
            openingPicker = true
            openMusicLauncher.launch(arrayOf("audio/*"))
        }
        CremaStorageFolderBridge.registerLauncher { callback ->
            pendingTreeCallback = callback
            openingPicker = true
            openTreeLauncher.launch(null)
        }

        if (android.os.Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS) !=
            android.content.pm.PackageManager.PERMISSION_GRANTED
        ) {
            openingPicker = true
            notifPermissionLauncher.launch(android.Manifest.permission.POST_NOTIFICATIONS)
        }

        setContent {
            App(welcomeGeneration = welcomeGeneration.intValue, onBottomBarSurface = ::syncBottomSystemBar,
                launcherIconSettings = { LauncherIconSettings() }, onSystemBarAppearance = ::syncThemeSystemBars)
        }
    }

    private fun syncThemeSystemBars(lightSurface: Boolean) {
        if (themeLightSurface != lightSurface) {
            themeLightSurface = lightSurface
            applySystemBarAppearance()
        }
    }
    private fun syncBottomSystemBar(lightSurface: Boolean?) {
        bottomLightSurface = lightSurface
        applySystemBarAppearance()
    }

    @Suppress("DEPRECATION")
    private fun applySystemBarAppearance() {
        val systemLight = resources.configuration.uiMode and android.content.res.Configuration.UI_MODE_NIGHT_MASK !=
            android.content.res.Configuration.UI_MODE_NIGHT_YES
        val light = themeLightSurface ?: systemLight
        val controller = WindowCompat.getInsetsController(window, window.decorView)
        controller.isAppearanceLightStatusBars = light
        window.statusBarColor = android.graphics.Color.TRANSPARENT
        if (android.os.Build.VERSION.SDK_INT >= 26) {
            window.navigationBarColor = android.graphics.Color.TRANSPARENT
            controller.isAppearanceLightNavigationBars = bottomLightSurface ?: light
        } else {
            // Before dark navigation icons were available, retain legible white icons.
            window.navigationBarColor = android.graphics.Color.BLACK
        }
        if (android.os.Build.VERSION.SDK_INT >= 29) window.isNavigationBarContrastEnforced = false
    }

    private fun readUriAsPickedFile(uri: Uri): PickedTestFile? {
        return runCatching {
            val resolver = contentResolver
            var displayName = "archivo_android"
            resolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) {
                    val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (idx >= 0) {
                        displayName = cursor.getString(idx) ?: displayName
                    }
                }
            }
            val mime = resolver.getType(uri) ?: "application/octet-stream"
            val bytes = resolver.openInputStream(uri)?.use { it.readBytes() } ?: return null
            if (bytes.size > 50 * 1024 * 1024) return null
            PickedTestFile(filename = displayName, mimeType = mime, bytes = bytes, sourceUri = uri.toString())
        }.getOrNull()
    }
}

@Preview
@Composable
fun AppAndroidPreview() {
    App()
}
