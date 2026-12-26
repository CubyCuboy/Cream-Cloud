package com.cremacloud.ui

import com.cremacloud.core.tr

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
          catch (_: Exception) { issue = tr("ui_no_se_pudieron_consultar_4de3d712") }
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
                  catch (failure: Exception) { issue = failure.message ?: tr("ui_no_se_pudo_abrir_1cde9310", id.label) }
                finally { busy = false }
            }
        }
    }

    val visible = detectedEmulators(inventory)
    LaunchedEffect(Unit) { refresh() }
    SettingsCard(tr("ui_emuladores_detectados_d4e72dc6")) {
        Text(if (phone) tr("ui_creamcloud_distingue_la_app_bbe1b206")
             else tr("ui_cemu_se_detecta_automaticamente_a1b4ce95"),
            style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        OutlinedButton(onClick = { scope.launch { refresh() } }, enabled = !busy && !activeBusy) { Text(tr("ui_buscar_de_nuevo_e31bed9e")) }
        if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
        else if (visible.isEmpty() && issue == null) {
            Text(tr("ui_no_se_detectaron_emuladores_c0010d46"), style = MaterialTheme.typography.bodySmall)
            if (allowConfigure && !phone) OutlinedButton(enabled = !activeBusy, onClick = { configure(WiiUEmulator.CEMU) }) {
                Text(tr("ui_elegir_carpeta_de_cemu_c941c716"))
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
                if (active == id) Text(tr("ui_seleccionado_6b3b09a7"), style = MaterialTheme.typography.labelMedium)
            }
            if (install != null) {
                Text(install.location, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text(tr("ui_juegos_con_partida_cuentas_66cdd0cc", games.size, install.profiles.size), style = MaterialTheme.typography.labelLarge)
            } else {
                Text(when {
                    busy -> tr("ui_buscando_9870b9e5")
                    record.accessUnavailable -> tr("ui_la_ruta_guardada_no_e471ee92")
                    record.installed && phone -> tr("ui_instalado_carpeta_de_partidas_efa1ae43")
                    record.installed -> tr("ui_detectado_falta_identificar_la_3f1af43a")
                    else -> tr("ui_no_detectado_150cb9d8")
                }, style = MaterialTheme.typography.bodySmall)
            }

            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                if (install != null) OutlinedButton(onClick = {
                    if (opened == id.name) opened = null else { opened = id.name; accountTab = false; limit = INVENTORY_PAGE }
                }) { Text(if (opened == id.name) tr("ui_cerrar_ficha_62318597") else tr("ui_ver_ficha_ce3441e2")) }
                if (allowConfigure) OutlinedButton(enabled = !busy && !activeBusy, onClick = { configure(id) }) {
                    Text(if (phone) tr("ui_autorizar_carpeta_34e4c424") else tr("ui_elegir_carpeta_de_cemu_c941c716"))
                }
                if (onSelect != null && active != id) OutlinedButton(enabled = !busy && !activeBusy, onClick = { onSelect(id) }) { Text(tr("ui_seleccionar_2b83192b")) }
            }
            if (opened == id.name && install != null) {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(selected = !accountTab, onClick = { accountTab = false; limit = INVENTORY_PAGE }, label = { Text(tr("ui_partidas_64f94394")) })
                    FilterChip(selected = accountTab, onClick = { accountTab = true; limit = INVENTORY_PAGE }, label = { Text(tr("ui_cuentas_dbda7d8b")) })
                }
                if (accountTab) {
                    if (install.profiles.isEmpty()) Text(tr("ui_no_hay_cuentas_detectadas_ec9fcb2a"))
                    install.profiles.take(limit).forEach { account ->
                        Text(account.displayName, style = MaterialTheme.typography.titleSmall)
                        val count = games.count { account.id in it.saves }
                        Text(tr("ui_juegos_con_partida_e75630e4", account.id, if (account.id == install.activeProfileId) tr("ui_activa_ef5f1e61") else "", count),
                            style = MaterialTheme.typography.bodySmall)
                    }
                } else {
                    if (games.isEmpty()) Text(tr("ui_no_hay_partidas_detectadas_d7418ceb"))
                    val byId = remember(install) { install.profiles.associateBy { it.id } }
                    games.take(limit).forEach { game ->
                        Text(game.name, style = MaterialTheme.typography.titleSmall)
                        Text(listOfNotNull(game.productCode, game.id, game.saves.joinToString { byId[it]?.name ?: it })
                            .joinToString(" · "), style = MaterialTheme.typography.bodySmall)
                    }
                }
                if (limit < (if (accountTab) install.profiles.size else games.size)) {
                    OutlinedButton(onClick = { limit += INVENTORY_PAGE }) { Text(tr("ui_mostrar_mas_2acdc4ed")) }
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
