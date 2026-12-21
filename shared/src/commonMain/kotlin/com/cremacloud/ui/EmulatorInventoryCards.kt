package com.cremacloud.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Surface
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import com.cremacloud.workspaceReadableInk
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cremacloud.core.*
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

private const val INVENTORY_PAGE = 20

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun EmulatorInventoryCards(
    allowConfigure: Boolean = true,
    active: WiiUEmulator? = null,
    activeBusy: Boolean = false,
    onSelect: ((WiiUEmulator) -> Unit)? = null,
    onConfigured: () -> Unit = {},
    onInventory: (List<EmulatorInventory>) -> Unit = {}
) {
    val scope = rememberCoroutineScope()
    val phone = remember { getPlatformInfo().deviceType.isAndroid }
    var inventory by remember { mutableStateOf<List<EmulatorInventory>>(emptyList()) }
    var busy by remember { mutableStateOf(true) }
    var issue by remember { mutableStateOf<String?>(null) }
    var opened by rememberSaveable { mutableStateOf<String?>(null) }
    var accountTab by rememberSaveable { mutableStateOf(false) }
    var limit by rememberSaveable { mutableIntStateOf(INVENTORY_PAGE) }

    suspend fun refresh() {
        busy = true
        issue = null
        try {
            inventory = CemuSaves.inspect()
            onInventory(inventory)
        } catch (cancel: CancellationException) { throw cancel }
          catch (_: Exception) { issue = "No se pudieron consultar los emuladores. Puedes volver a buscar." }
        finally { busy = false }
    }

    fun configure(id: WiiUEmulator) {
        chooseCemuFolder { path ->
            if (path == null) return@chooseCemuFolder
            scope.launch {
                busy = true
                issue = null
                try {
                    val configured = CemuSaves.configureFor(id, path)
                    inventory = inventory.filterNot { it.emulator == id } + EmulatorInventory(id, true, configured)
                    onInventory(inventory)
                    onConfigured()
                } catch (cancel: CancellationException) { throw cancel }
                  catch (failure: Exception) { issue = failure.message ?: "No se pudo abrir la carpeta de ${id.label}." }
                finally { busy = false }
            }
        }
    }

    val visible = detectedEmulators(inventory)
    LaunchedEffect(Unit) { refresh() }
    SettingsCard("Emuladores detectados") {
        Text(if (phone) "CreamCloud distingue la app instalada de la carpeta de partidas autorizada."
             else "Cemu se detecta automáticamente o puedes indicar su carpeta de datos.",
            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        OutlinedButton(onClick = { scope.launch { refresh() } }, enabled = !busy && !activeBusy) { Text("Buscar de nuevo") }
        if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
        else if (visible.isEmpty() && issue == null) {
            Text("No se detectaron emuladores.", style = MaterialTheme.typography.bodySmall)
            if (allowConfigure && !phone) OutlinedButton(enabled = !activeBusy, onClick = { configure(WiiUEmulator.CEMU) }) {
                Text("Elegir carpeta de Cemu")
            }
        }
        issue?.let { Text(it, color = MaterialTheme.colorScheme.error) }
    }
    visible.forEach { record -> key(record.emulator) {
        val id = record.emulator
        val install = record.install
        val games = remember(install) { install?.titles.orEmpty().filter { it.saves.isNotEmpty() } }
        GlassSurface(modifier = Modifier.fillMaxWidth()) {
            Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                EmulatorBrandIcon(id, install, Modifier.size(36.dp))
                Text(id.label, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
                if (active == id) Text("Seleccionado", style = MaterialTheme.typography.labelMedium)
            }
            if (install != null) {
                Text(install.location, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text("${games.size} juegos con partida · ${install.profiles.size} cuentas", style = MaterialTheme.typography.labelLarge)
            } else {
                Text(when {
                    busy -> "Buscando…"
                    record.accessUnavailable -> "La ruta guardada no está disponible. Vuelve a elegir la carpeta."
                    record.installed && phone -> "Instalado · carpeta de partidas sin acceso"
                    record.installed -> "Detectado · falta identificar la carpeta de datos"
                    else -> "No detectado"
                }, style = MaterialTheme.typography.bodySmall)
            }

            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                if (install != null) OutlinedButton(onClick = {
                    if (opened == id.name) opened = null else { opened = id.name; accountTab = false; limit = INVENTORY_PAGE }
                }) { Text(if (opened == id.name) "Cerrar ficha" else "Ver ficha") }
                if (allowConfigure) OutlinedButton(enabled = !busy && !activeBusy, onClick = { configure(id) }) {
                    Text(if (phone) "Autorizar carpeta" else "Elegir carpeta de Cemu")
                }
                if (onSelect != null && active != id) OutlinedButton(enabled = !busy && !activeBusy, onClick = { onSelect(id) }) { Text("Seleccionar") }
            }
            if (opened == id.name && install != null) {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(selected = !accountTab, onClick = { accountTab = false; limit = INVENTORY_PAGE }, label = { Text("Partidas") })
                    FilterChip(selected = accountTab, onClick = { accountTab = true; limit = INVENTORY_PAGE }, label = { Text("Cuentas") })
                }
                if (accountTab) {
                    if (install.profiles.isEmpty()) Text("No hay cuentas detectadas.")
                    install.profiles.take(limit).forEach { account ->
                        Text(account.name, style = MaterialTheme.typography.titleSmall)
                        val count = games.count { account.id in it.saves }
                        Text("${account.id}${if (account.id == install.activeProfileId) " · Activa" else ""} · $count juegos con partida",
                            style = MaterialTheme.typography.bodySmall)
                    }
                } else {
                    if (games.isEmpty()) Text("No hay partidas detectadas.")
                    val byId = remember(install) { install.profiles.associateBy { it.id } }
                    games.take(limit).forEach { game ->
                        Text(game.name, style = MaterialTheme.typography.titleSmall)
                        Text(listOfNotNull(game.productCode, game.id, game.saves.joinToString { byId[it]?.name ?: it })
                            .joinToString(" · "), style = MaterialTheme.typography.bodySmall)
                    }
                }
                if (limit < (if (accountTab) install.profiles.size else games.size)) {
                    OutlinedButton(onClick = { limit += INVENTORY_PAGE }) { Text("Mostrar más") }
                }
            }
            }
        }
    } }
}

@Composable
internal fun EmulatorBrandIcon(emulator: WiiUEmulator, install: CemuInstall?, modifier: Modifier) {
    val bitmap by produceState<ImageBitmap?>(null, emulator, install?.location) {
        value = withContext(Dispatchers.IO) { emulatorAppIcon(emulator, install) }
    }
    val scheme = MaterialTheme.colorScheme
    val color = if (emulator == WiiUEmulator.CEMU) scheme.primaryContainer else scheme.tertiaryContainer
    val ink = workspaceReadableInk(if (emulator == WiiUEmulator.CEMU) scheme.onPrimaryContainer else scheme.onTertiaryContainer, color)
    Surface(modifier, shape = RoundedCornerShape(9.dp), color = color) {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            val icon = bitmap
            if (icon != null) Image(icon, null, Modifier.fillMaxSize(.88f), contentScale = ContentScale.Fit)
            else Text(if (emulator == WiiUEmulator.CEMU) "C" else "F",
                color = ink, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
        }
    }
}
