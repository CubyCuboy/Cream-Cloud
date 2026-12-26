package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import com.cremacloud.ui.FeedbackMaterialButton as Button
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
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
import com.cremacloud.core.ALL_LOCAL_PROFILES
import com.cremacloud.core.favoriteScopeId
import com.cremacloud.core.localSaveScope
import com.cremacloud.core.profilesWithSaves
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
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
    val eligible=game?.let(install::profilesWithSaves).orEmpty()
    val identities=install.profiles.map { it.id to it.name }
    val (favorite,toggleFavorite)=rememberFavoriteProfile(install.favoriteScopeId(),identities)
    val sharedOnly=game?.saves?.contains("common")==true
    var explicit by remember(install.rootId,gameId,identities,game?.saves) { mutableStateOf(false) }
    var profile by remember(install.rootId,gameId,identities,game?.saves) {
        mutableStateOf(eligible.singleOrNull()?.id ?: "common".takeIf { game?.saves==listOf("common") })
    }
    LaunchedEffect(favorite,gameId,identities) {
        if(!explicit&&eligible.any { it.id==favorite })profile=favorite
    }
    val selectedIds=localSaveScope(profile,eligible,sharedOnly)
    var includeCommon by remember(gameId,profile) { mutableStateOf(false) }
    var closed by remember(install.rootId,gameId,profile,includeCommon) { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }
    var done by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<String?>(null) }
    AlertDialog(
        onDismissRequest = { if (!busy) onClose() },
        title = { Text(tr("ui_extraer_partida_de_0c22c080", emulatorName)) },
        text = {
            Column(Modifier.heightIn(max = 420.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                result?.let { Text(it) }
                if (busy) LinearProgressIndicator()
                if (!done) {
                    CemuChoice(tr("ui_juego_de9aa2bb"),titles.map { it.id to "${it.name} · ${it.id}" },gameId,enabled=!busy) { gameId=it }
                    if(game!=null) {
                        val options=eligible.map { it.id to ("${it.displayName} · ${it.id}" +
                            if(it.id==favorite)" · "+tr("profile_scope_favorite")else "") }.toMutableList()
                        if(eligible.size>1)options+=ALL_LOCAL_PROFILES to tr("profile_scope_all",eligible.size)
                        if(sharedOnly)options+="common" to tr("ui_datos_compartidos_446bdd11")
                        CemuChoice(tr("ui_perfil_en_d0466f61",emulatorName),options,profile,
                            portraits=eligible.associate { it.id to it.portrait },enabled=!busy) { explicit=true;profile=it }
                        val omitted=game.saves.count { id -> id!="common"&&eligible.none { it.id==id } }
                        if(omitted>0)Text(tr("profile_scope_orphan",omitted))
                        if(profile in eligible.map { it.id }) TextButton(enabled=!busy,onClick={profile?.let(toggleFavorite)}) {
                            Text(tr(if(profile==favorite)"profile_scope_unfavorite" else "profile_scope_set_favorite"))
                        }
                        if(profile==ALL_LOCAL_PROFILES)Text(eligible.joinToString { it.displayName+" · "+it.id })
                    }
                    if (selectedIds.isNotEmpty() && profile != "common") {
                        Text(tr("ui_se_conserva_el_id_c9708e15"))
                        if (game?.saves?.contains("common") == true) Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(includeCommon, { includeCommon = it }, enabled=!busy)
                            Text(tr("ui_incluir_datos_compartidos_del_0ebb8233"))
                        }
                    }
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(closed, { closed = it }, enabled = !busy)
                        Text(tr("ui_confirmo_que_esta_cerrado_514d67b3", emulatorName))
                    }
                }
            }
        },
        confirmButton = {
            if (done) TextButton(onClick = onClose) { Text(tr("ui_cerrar_4b0816bb")) }
            else Button(enabled=!busy&&closed&&game!=null&&selectedIds.isNotEmpty(),onClick={
                val title=game?:return@Button
                val accounts=selectedIds.toSet().takeIf { it.isNotEmpty() }?:return@Button
                val shared=includeCommon&&"common" !in accounts
                busy=true
                scope.launch {
                    try {
                        val backup=CemuSaves.extractGameProfiles(install,title,accounts,shared)
                        connection.loadReceived()
                        result = tr("ui_esta_en_recibidos_desde_464b3d3a", backup.name)
                        done = true
                    } catch (failure: CancellationException) {
                        throw failure
                    } catch (failure: Exception) {
                        result = failure.message ?: tr("ui_no_se_pudo_extraer_0dade05b")
                    } finally { busy = false }
                }
            }) { Text(tr("ui_extraer_cd1dcfa4")) }
        },
        dismissButton = { if (!done) TextButton(enabled = !busy, onClick = onClose) { Text(tr("ui_cancelar_c111e0ab")) } }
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
                check(CemuSaves.selectedEmulator() == selected) { tr("ui_elige_de_nuevo_el_2550a6ff") }
                CemuSaves.configure(path)
            }
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            result = e.message ?: tr("ui_revisa_el_permiso_de_72c9520d")
        } finally { busy = false }
    }

    LaunchedEffect(emulator) { discover() }
    val current = install?.takeIf { it.emulator == emulator }
    val (favorite,_)=rememberFavoriteProfile(current?.favoriteScopeId().orEmpty(),
        current?.profiles.orEmpty().map { it.id to it.name })
    val origin = source
    val destination = if (origin == "common") "common" else target
    val matching = backup.games.filter { g -> g.profiles.any { it.id == origin } }
    val games = if (all) matching else listOf(game)
    val withCommon = games.filter { g -> g.profiles.any { it.id == "common" } }
    AlertDialog(
        onDismissRequest = { if (!busy) onClose() },
        title = { Text(tr("ui_restaurar_partidas_6a761f69")) },
        text = {
            Column(Modifier.heightIn(max = 460.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                result?.let { Text(it) }
                if (busy) LinearProgressIndicator()
                if (!busy && !complete) {
                    CemuChoice(tr("ui_emulador_6a4a77ac"), options.map { it.name to it.label }, emulator?.name) { name ->
                        install = null
                        target = null
                        val next = options.first { it.name == name }
                        if (next == emulator) scope.launch { discover() } else emulator = next
                    }
                    if (emulator != null) {
                        Text(tr("ui_elige_un_emulador_por_c4bf387f"))
                        Text(current?.location ?: tr("ui_elige_en_el_menu_9a1e79ba", emulator?.label))
                        OutlinedButton(onClick = {
                            chooseCemuFolder { path -> if (path != null) scope.launch { discover(path) } }
                        }) { Text(tr("ui_elegir_carpeta_6df3874d")) }
                    }
                    CemuChoice(tr("ui_origen_90ae39c7", backup.name), game.profiles.map { it.id to "${it.displayName} · ${it.id}" }, origin) {
                        source = it; target = null; closed = false; all = false; common = false
                    }
                    if (current != null && origin != null && origin != "common") {
                        if (current.profiles.isEmpty()) Text(tr("ui_crea_o_selecciona_una_ddd196b3"))
                        else CemuChoice(tr("ui_cuenta_local_b16bd3b3"),current.profiles.map { p ->
                            p.id to ("${p.displayName} · ${p.id}"+
                                (if(p.id==current.activeProfileId)tr("ui_activa_103336a6")else "")+
                                (if(p.id==favorite)" · "+tr("profile_scope_favorite")else ""))
                        },target,portraits=current.profiles.associate { it.id to it.portrait }) { target=it;closed=false }
                        if (matching.size > 1) Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(all, { all = it; closed = false; common = false })
                            Text(tr("ui_todo_el_perfil_juegos_a90f8e41", matching.size))
                        }
                        if (withCommon.isNotEmpty()) Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(common, { common = it; closed = false })
                            Text(tr("ui_reemplazar_tambien_los_datos_7655003a", withCommon.size))
                        }
                    }
                    if (current != null && origin != null && destination != null) {
                        Text("${current.emulator.label} · $origin → $destination")
                        Text(if (origin == "common") tr("ui_afecta_a_todas_las_a6839a46") else tr("ui_se_conserva_la_identidad_64133aa3"))
                        Text(tr("ui_destino_local_6e882c04", current.location))
                        Text(tr("ui_el_respaldo_no_verifica_e198f8d0"))
                        games.forEach { g ->
                            val existing = current.titles.firstOrNull { it.id == g.id }?.saves.orEmpty()
                            val action = if (destination in existing) tr("ui_reemplazar_b0c98489") else tr("ui_crear_48a0686f")
                            val shared = if (common && g in withCommon) tr("ui_compartidos_176c3094") else ""
                            Text("$action · ${g.name} · ${g.id}$shared")
                        }
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Checkbox(closed, { closed = it })
                            Text(tr("ui_cerre_y_revise_los_ae36a1cf", current.emulator.label))
                        }
                    }
                }
            }
        },
        confirmButton = {
            if (complete) TextButton(onClick = onClose) { Text(tr("ui_cerrar_4b0816bb")) }
            else Button(enabled = !busy && closed && current != null && origin != null && destination != null, onClick = {
                if (current == null || origin == null || destination == null) return@Button
                busy = true
                scope.launch {
                    try {
                        val copies = CemuSaves.restoreProfile(current, backup, games, origin, destination, common)
                        result = tr("ui_restauracion_verificada_en_copias_d6ea9765", current.emulator.label, destination, copies.size)
                        complete = true
                    } catch (e: CancellationException) { throw e }
                    catch (e: Exception) { result = e.message ?: tr("ui_no_se_pudo_restaurar_5b36c4f4"); closed = false }
                    finally { busy = false }
                }
            }) { Text(tr("ui_restaurar_f9cdc1b4")) }
        },
        dismissButton = { if (!complete) TextButton(enabled = !busy, onClick = onClose) { Text(tr("ui_cancelar_c111e0ab")) } }
    )
}

/** Render a true decoded portrait when available. A neutral account symbol
 * is never presented as an invented Mii. */
@Composable
internal fun ProfileChoicePortrait(bytes:ByteArray?,description:String?) {
    val bitmap=remember(bytes) { bytes?.let { decodeImagePreviewOrNull(it,"mii.png","image/png") } }
    if(bitmap!=null)MiiPortrait(bitmap,description,Modifier.size(34.dp))
    else InteriorGlyph(InteriorIcon.CUENTA,Modifier.size(23.dp),MaterialTheme.colorScheme.onSurfaceVariant)
}

@Composable
internal fun CemuChoice(label:String,options:List<Pair<String,String>>,selected:String?,
    portraits:Map<String,ByteArray?> = emptyMap(),enabled:Boolean=true,onSelect:(String)->Unit) {
    var expanded by remember { mutableStateOf(false) }
    LaunchedEffect(enabled) { if(!enabled)expanded=false }
    Text(label)
    Column {
        OutlinedButton(enabled=enabled&&options.isNotEmpty(),onClick={expanded=true}) {
            val choice=options.firstOrNull { it.first==selected }
            Row(verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(7.dp)) {
                if(choice!=null&&choice.first in portraits)ProfileChoicePortrait(portraits[choice.first],choice.second)
                Text(choice?.second?:tr("ui_seleccionar_2b83192b"))
            }
        }
        DropdownMenu(expanded=expanded&&enabled,onDismissRequest={expanded=false},modifier=Modifier.heightIn(max=320.dp)) {
            options.forEach { (id,name) ->
                DropdownMenuItem(text={
                    Row(verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(8.dp)) {
                        if(id in portraits)ProfileChoicePortrait(portraits[id],name)
                        Text(name)
                    }
                },onClick={expanded=false;onSelect(id)})
            }
        }
    }
}
