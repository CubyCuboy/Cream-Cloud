package com.cremacloud.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cremacloud.core.clearCoverPreviewCache
import com.cremacloud.core.coverPreviewCacheBytes
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun ConfigScreen(
    currentName: String,
    startupDestination: StartupDestination,
    uiMode: UiMode,
    onUiModeChange: (UiMode) -> Unit,
    receiveAlways: Boolean,
    onReceiveAlwaysChange: (Boolean) -> Unit,
    onClearTransferHistory: () -> Unit,
    onRescanSharedFolder: () -> Unit,
    onOpenSavesFolder: () -> Boolean,
    storageFolderLabel: String?,
    onPickStorageFolder: () -> Unit,
    onOpenCovers: () -> Unit,
    smartDownload: Boolean,
    onSmartDownloadChange: (Boolean) -> Unit,
    onOpenThemeSettings: () -> Unit,
    onStartupDestinationChange: (StartupDestination) -> Unit,
    onSave: (String) -> Unit,
    driveConnection: DriveConnection,
    onOpenDrive: () -> Unit,
    onNotify: (String) -> Unit
) {
    var name by rememberSaveable(currentName) { mutableStateOf(currentName) }
    val device: @Composable () -> Unit = {
        if (com.cremacloud.core.getPlatformInfo().deviceType.isAndroid) {
            var updatesOpen by rememberSaveable { mutableStateOf(false) }
            SettingsCard("Actualizaciones") {
                Button(onClick = { updatesOpen = !updatesOpen }) {
                    Text(if (updatesOpen) "Cerrar" else "Buscar actualizaciones")
                }
                if (updatesOpen) AppUpdatesPanel()
            }
        }
        SettingsCard("Google Drive") {
            DriveAccountControls(driveConnection, onOpenDrive)
        }
        SettingsCard("Dispositivo") {
            OutlinedTextField(
                value = name,
                onValueChange = { name = it },
                label = { Text("Nombre del dispositivo") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
            Button(
                onClick = {
                    onSave(name.trim())
                    onNotify("Nombre guardado")
                },
                enabled = name.isNotBlank() && name.trim() != currentName
            ) { Text("Guardar nombre") }

            Text("Pantalla de inicio", style = MaterialTheme.typography.titleSmall)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                StartupDestination.entries.forEach { destination ->
                    FilterChip(
                        selected = startupDestination == destination,
                        onClick = { onStartupDestinationChange(destination) },
                        label = { Text(destination.labelEs) }
                    )
                }
            }
        }
        SettingsCard("Apariencia") {
            SettingsDescription("Elige el tema y el estilo de botones de Cream Cloud.")
            OutlinedButton(onClick = onOpenThemeSettings) { Text("Temas y estilos") }
            Text("Modo de interfaz", style = MaterialTheme.typography.titleSmall)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FilterChip(uiMode == UiMode.SIMPLE, { onUiModeChange(UiMode.SIMPLE) }, { Text("Simple") })
                FilterChip(uiMode == UiMode.ADVANCED, { onUiModeChange(UiMode.ADVANCED) }, { Text("Avanzado") })
            }
            SettingsDescription("El modo avanzado muestra el historial, los paquetes y las pruebas de conexión.")
        }
    }

    val files: @Composable () -> Unit = {
        SettingsCard("Archivos y transferencias") {
            Text("Archivos entrantes", style = MaterialTheme.typography.titleSmall)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FilterChip(!receiveAlways, { onReceiveAlwaysChange(false) }, { Text("Preguntar siempre") })
                FilterChip(receiveAlways, { onReceiveAlwaysChange(true) }, { Text("Aceptar siempre") })
            }
            Text("Carpeta de destino", style = MaterialTheme.typography.titleSmall)
            SettingsDescription(storageFolderLabel ?: "Descargas/CremaCloud (predeterminada)")
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                OutlinedButton(onClick = onPickStorageFolder) { Text("Elegir carpeta") }
                OutlinedButton(onClick = {
                    if (!onOpenSavesFolder()) onNotify("No se pudo abrir la carpeta de archivos recibidos.")
                }) { Text("Abrir carpeta") }
            }
        }
        SettingsCard("Historial de transferencias") {
            SettingsDescription("Puedes volver a escanear los archivos recibidos para restaurar el historial.")
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                OutlinedButton(onClick = {
                    onRescanSharedFolder()
                    onNotify("Escaneando archivos recibidos…")
                }) { Text("Escanear carpeta") }
                TextButton(onClick = {
                    onClearTransferHistory()
                    onNotify("Historial limpiado. Los archivos descargados se conservan.")
                }) { Text("Limpiar historial") }
            }
        }
        SettingsCard("Carátulas de juegos") {
            Row(
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("Descarga inteligente", style = MaterialTheme.typography.titleSmall)
                    SettingsDescription(
                        "Descarga automáticamente la carátula cuando reconoce el nombre o el código del juego en un archivo guardado en Saves."
                    )
                }
                Switch(
                    checked = smartDownload,
                    onCheckedChange = onSmartDownloadChange,
                    modifier = Modifier.semantics { contentDescription = "Descarga inteligente" }
                )
            }
            OutlinedButton(onClick = onOpenCovers) { Text("Abrir carátulas") }
            CoverCacheSettings()
        }
    }

    BoxWithConstraints(Modifier.fillMaxSize()) {
        val wide = maxWidth >= 840.dp
        Column(
            Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = 4.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            if (wide) {
                Row(horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                    Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(16.dp)) { device() }
                    Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(16.dp)) { files() }
                }
            } else {
                device()
                files()
            }
        }
    }
}

@Composable
private fun CoverCacheSettings() {
    val scope = rememberCoroutineScope()
    var size by remember { mutableStateOf<Long?>(null) }
    var busy by remember { mutableStateOf(true) }
    var message by remember { mutableStateOf<String?>(null) }

    LaunchedEffect(Unit) {
        val result = withContext(Dispatchers.IO) { runCatching { coverPreviewCacheBytes() } }
        size = result.getOrNull()
        if (result.isFailure) message = "No se pudo consultar el tamaño de la caché."
        busy = false
    }

    Text("Caché de carátulas", style = MaterialTheme.typography.titleSmall)
    SettingsDescription(
        "Libera el espacio que ocupan las vistas previas de carátulas pendientes de descargar."
    )
    Text(
        size?.let { "Espacio usado: ${formatByteSize(it.coerceAtMost(Int.MAX_VALUE.toLong()).toInt())}" }
            ?: if (busy) "Calculando espacio usado…" else "Espacio usado no disponible",
        style = MaterialTheme.typography.bodyMedium
    )
    OutlinedButton(
        enabled = !busy && size != 0L,
        onClick = {
            busy = true
            message = null
            scope.launch {
                val result = withContext(Dispatchers.IO) { runCatching { clearCoverPreviewCache() } }
                result.onSuccess { remaining -> size = remaining }
                message = if (result.getOrNull() == 0L) "Caché eliminada."
                else "No se pudo eliminar toda la caché. Inténtalo de nuevo."
                busy = false
            }
        }
    ) { Text(if (busy && size != null) "Limpiando…" else "Limpiar caché") }
    message?.let { SettingsDescription(it) }
}

@Composable
internal fun SettingsCard(title: String, content: @Composable ColumnScope.() -> Unit) {
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(18.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold)
            content()
        }
    }
}

@Composable
private fun SettingsDescription(text: String) {
    Text(text, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
}
