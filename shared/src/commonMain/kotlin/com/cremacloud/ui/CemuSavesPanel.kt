package com.cremacloud.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import com.cremacloud.ui.FeedbackMaterialButton as Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.LinearProgressIndicator
import com.cremacloud.ui.FeedbackMaterialOutlinedButton as OutlinedButton
import com.cremacloud.core.emulatorOptions
import androidx.compose.material3.Text
import com.cremacloud.ui.FeedbackMaterialTextButton as TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.BackupGame
import com.cremacloud.core.CemuInstall
import com.cremacloud.core.CemuSaves
import com.cremacloud.core.CemuTitle
import com.cremacloud.core.ReceivedBackup
import com.cremacloud.core.chooseCemuFolder
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

@Composable
internal fun CemuExtractDialog(install: CemuInstall, connection: DriveConnection, emulatorName: String, onClose: () -> Unit) {
    val scope = rememberCoroutineScope()
    val titles = install.titles.filter { it.saves.isNotEmpty() }
    var gameId by remember { mutableStateOf(titles.singleOrNull()?.id) }
    val game: CemuTitle? = titles.firstOrNull { it.id == gameId }
    var profile by remember(gameId) { mutableStateOf(game?.saves?.filter { it != "common" }?.singleOrNull() ?: game?.saves?.singleOrNull()) }
    var includeCommon by remember(gameId) { mutableStateOf(false) }
    var closed by remember { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }
    var done by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<String?>(null) }
    AlertDialog(
        onDismissRequest = { if (!busy) onClose() },
        title = { Text("Extraer partida de $emulatorName") },
        text = {
            Column(Modifier.heightIn(max = 420.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                result?.let { Text(it) }
                if (busy) LinearProgressIndicator()
                if (!done) {
                    CemuChoice("Juego", titles.map { it.id to "${it.name} · ${it.id}" }, gameId) { gameId = it }
                    if (game != null) CemuChoice("Perfil en $emulatorName", game.saves.map { id ->
                        id to (install.profiles.firstOrNull { it.id == id }?.let { "${it.name} · $id" } ?: id)
                    }, profile) { profile = it }
                    if (profile != null && profile != "common") {
                        Text("Se conserva el ID de origen. El destino se elige al restaurar.")
                        if (game?.saves?.contains("common") == true) Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(includeCommon, { includeCommon = it })
                            Text("Incluir datos compartidos del juego")
                        }
                    }
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(closed, { closed = it }, enabled = !busy)
                        Text("Confirmo que $emulatorName está cerrado.")
                    }
                }
            }
        },
        confirmButton = {
            if (done) TextButton(onClick = onClose) { Text("Cerrar") }
            else Button(enabled = !busy && closed && game != null && profile != null, onClick = {
                val title = game ?: return@Button
                val account = profile ?: return@Button
                busy = true
                scope.launch {
                    try {
                        val backup = CemuSaves.extractGame(install, title, account, includeCommon)
                        connection.loadReceived()
                        result = "${backup.name} está en Recibidos. Desde ahí puedes enviarlo o guardarlo en un slot."
                        done = true
                    } catch (failure: CancellationException) {
                        throw failure
                    } catch (failure: Exception) {
                        result = failure.message ?: "No se pudo extraer la partida."
                    } finally { busy = false }
                }
            }) { Text("Extraer") }
        },
        dismissButton = { if (!done) TextButton(enabled = !busy, onClick = onClose) { Text("Cancelar") } }
    )
}

@Composable
internal fun CemuRestoreDialog(backup: ReceivedBackup, game: BackupGame, onClose: () -> Unit) {
    val scope = rememberCoroutineScope()
    val options = remember { emulatorOptions() }
    var emulator by remember { mutableStateOf(CemuSaves.selectedEmulator().takeIf { options.size == 1 }) }
    var install by remember { mutableStateOf<CemuInstall?>(null) }
    var source by remember(backup.id, game.id) { mutableStateOf(game.profiles.singleOrNull()?.id) }
    var target by remember { mutableStateOf<String?>(null) }
    var all by remember { mutableStateOf(false) }
    var common by remember { mutableStateOf(false) }
    var closed by remember { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<String?>(null) }
    var complete by remember { mutableStateOf(false) }

    suspend fun discover(path: String? = null) {
        val selected = emulator ?: return
        busy = true
        result = null
        install = null
        target = null
        closed = false
        try {
            install = if (path == null) CemuSaves.selectEmulator(selected) else {
                check(CemuSaves.selectedEmulator() == selected) { "Elige de nuevo el emulador." }
                CemuSaves.configure(path)
            }
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            result = e.message ?: "Revisa el permiso de la carpeta."
        } finally { busy = false }
    }

    LaunchedEffect(emulator) { discover() }
    val current = install?.takeIf { it.emulator == emulator }
    val origin = source
    val destination = if (origin == "common") "common" else target
    val matching = backup.games.filter { g -> g.profiles.any { it.id == origin } }
    val games = if (all) matching else listOf(game)
    val withCommon = games.filter { g -> g.profiles.any { it.id == "common" } }
    AlertDialog(
        onDismissRequest = { if (!busy) onClose() },
        title = { Text("Restaurar partidas") },
        text = {
            Column(Modifier.heightIn(max = 460.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                result?.let { Text(it) }
                if (busy) LinearProgressIndicator()
                if (!busy && !complete) {
                    CemuChoice("Emulador", options.map { it.name to it.label }, emulator?.name) { name ->
                        install = null
                        target = null
                        val next = options.first { it.name == name }
                        if (next == emulator) scope.launch { discover() } else emulator = next
                    }
                    if (emulator != null) {
                        Text("Elige un emulador por operación. Cada destino necesita su propia carpeta autorizada y su propio perfil.")
                        Text(current?.location ?: "Elige ${emulator?.label} en el menú lateral del selector y autoriza su carpeta de datos o mlc01.")
                        OutlinedButton(onClick = {
                            chooseCemuFolder { path -> if (path != null) scope.launch { discover(path) } }
                        }) { Text("Elegir carpeta") }
                    }
                    CemuChoice("Origen · ${backup.name}", game.profiles.map { it.id to "${it.name} · ${it.id}" }, origin) {
                        source = it; target = null; closed = false; all = false; common = false
                    }
                    if (current != null && origin != null && origin != "common") {
                        if (current.profiles.isEmpty()) Text("Crea o selecciona una cuenta en el emulador y vuelve a buscar.")
                        else CemuChoice("Cuenta local", current.profiles.map { p ->
                            p.id to ("${p.name} · ${p.id}" + if (p.id == current.activeProfileId) " · activa" else "")
                        }, target) { target = it; closed = false }
                        if (matching.size > 1) Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(all, { all = it; closed = false; common = false })
                            Text("Todo el perfil (${matching.size} juegos)")
                        }
                        if (withCommon.isNotEmpty()) Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(common, { common = it; closed = false })
                            Text("Reemplazar también los datos compartidos de ${withCommon.size} juegos para todas las cuentas")
                        }
                    }
                    if (current != null && origin != null && destination != null) {
                        Text("${current.emulator.label} · $origin → $destination")
                        Text(if (origin == "common") "Afecta a todas las cuentas." else "Se conserva la identidad de la cuenta local.")
                        Text("Destino local · ${current.location}")
                        Text("El respaldo no verifica si el guardado de Wii U estaba en USB o en memoria interna.")
                        games.forEach { g ->
                            val existing = current.titles.firstOrNull { it.id == g.id }?.saves.orEmpty()
                            val action = if (destination in existing) "Reemplazar" else "Crear"
                            val shared = if (common && g in withCommon) " + compartidos" else ""
                            Text("$action · ${g.name} · ${g.id}$shared")
                        }
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(closed, { closed = it })
                            Text("Cerré ${current.emulator.label} y revisé los destinos.")
                        }
                    }
                }
            }
        },
        confirmButton = {
            if (complete) TextButton(onClick = onClose) { Text("Cerrar") }
            else Button(enabled = !busy && closed && current != null && origin != null && destination != null, onClick = {
                if (current == null || origin == null || destination == null) return@Button
                busy = true
                scope.launch {
                    try {
                        val copies = CemuSaves.restoreProfile(current, backup, games, origin, destination, common)
                        result = "Restauración verificada en ${current.emulator.label} · $destination. Copias anteriores: ${copies.size}."
                        complete = true
                    } catch (e: CancellationException) { throw e }
                    catch (e: Exception) { result = e.message ?: "No se pudo restaurar."; closed = false }
                    finally { busy = false }
                }
            }) { Text("Restaurar") }
        },
        dismissButton = { if (!complete) TextButton(enabled = !busy, onClick = onClose) { Text("Cancelar") } }
    )
}

@Composable
internal fun CemuChoice(label: String, options: List<Pair<String, String>>, selected: String?, onSelect: (String) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Text(label)
    Column {
        OutlinedButton(onClick = { expanded = true }) {
            Text(options.firstOrNull { it.first == selected }?.second ?: "Seleccionar")
        }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }, modifier = Modifier.heightIn(max = 320.dp)) {
            options.forEach { (id, name) ->
                DropdownMenuItem(text = { Text(name) }, onClick = { expanded = false; onSelect(id) })
            }
        }
    }
}
