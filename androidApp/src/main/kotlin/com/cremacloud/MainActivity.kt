package com.cremacloud

import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import androidx.compose.ui.tooling.preview.Preview
import com.cremacloud.core.CremaAndroidContext
import com.cremacloud.core.CremaStorageFolderBridge
import com.cremacloud.testtransfer.CremaAndroidFileBridge
import com.cremacloud.testtransfer.PickedTestFile

class MainActivity : ComponentActivity() {

    private var pendingFileCallback: ((PickedTestFile?) -> Unit)? = null
    private var pendingTreeCallback: ((Uri?) -> Unit)? = null

    private val notifPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { _ ->
            // La notificación de estado se re-crea en las recomposiciones de App().
            com.cremacloud.core.ConnectionNotificationController.refreshLast(applicationContext)
        }

    private val openDocumentLauncher =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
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

    private val openTreeLauncher =
        registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri: Uri? ->
            val callback = pendingTreeCallback
            pendingTreeCallback = null
            callback?.invoke(uri)
        }

    private val storagePermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { _ ->
            // Solo relevante en Android 8-9 (API 26-28) para escribir en la carpeta
            // Descargas pública. En Android 10+ se usa MediaStore sin permisos.
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        CremaAndroidContext.init(applicationContext)
        CremaAndroidFileBridge.registerPicker { callback ->
            pendingFileCallback = callback
            openDocumentLauncher.launch(arrayOf("*/*"))
        }
        CremaStorageFolderBridge.registerLauncher { callback ->
            pendingTreeCallback = callback
            openTreeLauncher.launch(null)
        }

        if (android.os.Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS) !=
            android.content.pm.PackageManager.PERMISSION_GRANTED
        ) {
            notifPermissionLauncher.launch(android.Manifest.permission.POST_NOTIFICATIONS)
        }

        if (android.os.Build.VERSION.SDK_INT in 26..28 &&
            checkSelfPermission(android.Manifest.permission.WRITE_EXTERNAL_STORAGE) !=
            android.content.pm.PackageManager.PERMISSION_GRANTED
        ) {
            storagePermissionLauncher.launch(android.Manifest.permission.WRITE_EXTERNAL_STORAGE)
        }

        setContent {
            App(launcherIconSettings = { LauncherIconSettings() })
        }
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
