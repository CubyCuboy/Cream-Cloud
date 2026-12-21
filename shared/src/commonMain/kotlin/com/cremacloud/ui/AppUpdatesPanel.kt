package com.cremacloud.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.unit.dp
import com.cremacloud.updates.RELEASES_PAGE
import com.cremacloud.updates.UpdateCheck
import com.cremacloud.updates.UpdateTarget
import com.cremacloud.updates.checkAppUpdate
import com.cremacloud.updates.downloadAppUpdate
import kotlinx.coroutines.launch

@Composable
internal fun AppUpdatesPanel(mobile: Boolean) {
    val target = if (mobile) UpdateTarget.ANDROID else UpdateTarget.WINDOWS
    var checking by remember(target) { mutableStateOf(false) }
    var result by remember(target) { mutableStateOf<UpdateCheck?>(null) }
    var downloading by remember(target) { mutableStateOf(false) }
    var received by remember(target) { mutableStateOf(0L) }
    var localPath by remember(target) { mutableStateOf<String?>(null) }
    var downloadError by remember(target) { mutableStateOf(false) }
    val scope = rememberCoroutineScope()
    val uriHandler = LocalUriHandler.current
    Column(Modifier.fillMaxWidth().padding(12.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text("Versión instalada: $CREAM_CLOUD_VERSION", style = MaterialTheme.typography.titleMedium)
        Text("Canal de pruebas. CreamCloud no ejecuta los instaladores automáticamente.")
        Button(enabled = !checking && !downloading, onClick = {
            localPath = null
            downloadError = false
            checking = true
            scope.launch {
                try { result = checkAppUpdate(target) }
                finally { checking = false }
            }
        }) { Text(if (checking) "Buscando…" else if (result == UpdateCheck.Failed) "Reintentar" else "Buscar actualizaciones") }
        if (checking) LinearProgressIndicator(Modifier.fillMaxWidth())
        else when (val current = result) {
            UpdateCheck.NoChannel -> Text("Todavía no hay un canal de actualizaciones configurado para este equipo.")
            UpdateCheck.Unsupported -> Text("Esta compilación no admite este canal de actualizaciones.")
            UpdateCheck.Current -> Text("Ya tienes la versión publicada más reciente.")
            UpdateCheck.Failed -> Text("No se pudo consultar el canal de actualizaciones. Inténtalo de nuevo.")
            is UpdateCheck.Available -> {
                Text("Disponible: ${current.release.version}", style = MaterialTheme.typography.titleMedium)
                Text("${current.release.file} (${current.release.bytes / 1048576} MB)")
                if (current.release.notes.isNotBlank()) Text(current.release.notes)
                Button(enabled = !downloading && localPath == null, onClick = {
                    downloading = true
                    downloadError = false
                    received = 0L
                    scope.launch {
                        try {
                            localPath = downloadAppUpdate(target, current.release) { received = it }
                            downloadError = localPath == null
                        } finally {
                            downloading = false
                        }
                    }
                }) { Text("Descargar paquete de prueba") }
                if (downloading) {
                    LinearProgressIndicator(
                        progress = { (received.toDouble() / current.release.bytes).toFloat().coerceIn(0f,1f) },
                        modifier = Modifier.fillMaxWidth()
                    )
                    Text("Descargando y verificando el archivo…")
                }
                localPath?.let { Text("Archivo guardado. No se instaló ninguna actualización.\n" + it) }
                if (downloadError) Text("No se guardó el paquete. Comprueba el espacio disponible, la conexión y si el archivo ya existe.")
            }
            null -> Unit
        }
        OutlinedButton(onClick = { uriHandler.openUri(RELEASES_PAGE) }) { Text("Ver versiones en GitHub") }
    }
}
