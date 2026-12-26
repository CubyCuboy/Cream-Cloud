package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.Image
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import com.cremacloud.ui.FeedbackMaterialTextButton as TextButton
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.animation.AnimatedContent
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cremacloud.core.AccountBackupSummary
import com.cremacloud.core.AccountBackups
import com.cremacloud.core.BackupGame
import com.cremacloud.core.ReceivedBackup
import com.cremacloud.core.CemuInstall
import com.cremacloud.core.CemuSaves
import com.cremacloud.core.CemuTitle
import com.cremacloud.core.ALL_LOCAL_PROFILES
import com.cremacloud.core.favoriteScopeId
import com.cremacloud.core.localSaveScope
import com.cremacloud.core.profilesWithSaves
import com.cremacloud.core.SaveVersionComparison
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.GoogleDrive
import com.cremacloud.core.WiiUEmulator
import com.cremacloud.core.chooseCemuFolder
import com.cremacloud.core.detectedEmulators
import com.cremacloud.testtransfer.PickedTestFile
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

/** Secciones de la pantalla del emulador. */
private enum class EmulatorSection(private val titleKey: String) {
    GUARDADOS("ui_guardados_a48783e3"),
    CUENTAS("ui_cuentas_dbda7d8b"),
    AJUSTES("ui_ajustes_9751f876");

    val title: String get() = tr(titleKey)
}

@Composable
internal fun EmulatorScreen(
    onGameIdentities: suspend (List<String>) -> Unit = {},
    startInSettings: Boolean = false,
    startInAccounts: Boolean = false,
    driveConnection: DriveConnection,
    onSendBackup: (suspend (PickedTestFile) -> Unit)?,
    onNotify: (String) -> Unit
) {
    val scope = rememberCoroutineScope()
    var options by remember { mutableStateOf<List<WiiUEmulator>>(emptyList()) }
    var section by rememberSaveable(startInSettings, startInAccounts) {
        mutableStateOf(if (startInSettings) EmulatorSection.AJUSTES else if (startInAccounts) EmulatorSection.CUENTAS else EmulatorSection.GUARDADOS)
    }
    var emulator by remember { mutableStateOf(CemuSaves.selectedEmulator()) }
    var install by remember { mutableStateOf<CemuInstall?>(null) }
    var accountBackups by remember { mutableStateOf<List<AccountBackupSummary>>(emptyList()) }
    var busy by remember { mutableStateOf(false) }
    var status by remember { mutableStateOf<String?>(null) }
    suspend fun refreshData(select: WiiUEmulator? = null) {
        busy = true
        status = null
        try {
            if (select != null) CemuSaves.selectEmulator(select)
            val preferred = CemuSaves.selectedEmulator()
            val found = detectedEmulators(CemuSaves.inspect())
            options = found.map { it.emulator }
            val current = found.firstOrNull { it.emulator == preferred }
                ?: found.firstOrNull { it.install != null }
                ?: found.firstOrNull()
            emulator = current?.emulator ?: preferred
            install = current?.install
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            status = failure.message ?: tr("ui_no_se_pudo_leer_2d9349ea")
        } finally {
            busy = false
        }
    }

    LaunchedEffect(Unit) { refreshData() }
    LaunchedEffect(driveConnection.received) { accountBackups = AccountBackups.list() }
    val detectedIds = remember(install) { install?.titles.orEmpty().map { it.id }.distinct().sorted() }
    LaunchedEffect(detectedIds) {
        if (detectedIds.isNotEmpty()) onGameIdentities(detectedIds)
    }

    val pages = rememberSaveableStateHolder()
    val maxTravel = with(LocalDensity.current) { 42.dp.roundToPx() }
    val readingDirection = if (LocalLayoutDirection.current == LayoutDirection.Ltr) 1 else -1
    Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        SectionTabs(current = section, onSelect = { if (!busy) section = it })
        if (busy) LinearProgressIndicator(Modifier.fillMaxWidth().height(2.dp))
        status?.let { NoticeBanner(it) }

        AnimatedContent(
            targetState = section,
            modifier = Modifier.fillMaxWidth().weight(1f).clipToBounds(),
            transitionSpec = {
                val direction = if (targetState.ordinal > initialState.ordinal) 1 else -1
                workspacePanelMotion(direction * readingDirection, maxTravel)
            },
            label = tr("ui_secciones_de_biblioteca_ebf4d653")
        ) { page ->
            pages.SaveableStateProvider(page.name) {
                Column(
                    Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = 12.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    if (page != EmulatorSection.AJUSTES && options.size > 1) {
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            options.forEach { choice ->
                                FilterChip(selected = choice == emulator, enabled = !busy,
                                    onClick = { scope.launch { refreshData(select = choice) } },
                                    leadingIcon = { EmulatorBrandIcon(choice, null, Modifier.size(19.dp)) },
                                    label = { Text(choice.label) })
                            }
                        }
                    }
                    when (page) {
                        EmulatorSection.GUARDADOS -> SavesSection(
                            install, emulator, driveConnection, onSendBackup,
                            onRefresh = { scope.launch { refreshData() } }, onNotify = onNotify
                        )
                        EmulatorSection.CUENTAS -> AccountsSection(
                            accountBackups, install, emulator, driveConnection, onSendBackup,
                            onRefresh = { scope.launch { refreshData() } }, onNotify = onNotify
                        )
                        EmulatorSection.AJUSTES -> EmulatorInventoryCards(
                            active = emulator.takeIf { it in options },
                            activeBusy = busy,
                            onSelect = { option -> scope.launch { refreshData(select = option) } },
                            onConfigured = { scope.launch { refreshData() } }
                        )
                    }
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ pestañas */

@Composable
private fun SectionTabs(current: EmulatorSection, onSelect: (EmulatorSection) -> Unit) {
    CollectionTabs(listOf(tr("ui_guardados_a48783e3") to InteriorIcon.PARTIDAS, tr("ui_cuentas_dbda7d8b") to InteriorIcon.CUENTA,
        tr("ui_emuladores_157aabd0") to InteriorIcon.AJUSTES), current.ordinal, animatedSelection = true) { onSelect(EmulatorSection.entries[it]) }
}

@Composable
private fun NoticeBanner(message: String) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(MaterialTheme.colorScheme.secondaryContainer)
            .padding(horizontal = 14.dp, vertical = 10.dp)
    ) {
        Text(
            text = message,
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSecondaryContainer
        )
    }
}

/* ----------------------------------------------------------------- guardados */

@Composable
private fun SavesSection(
    install: CemuInstall?,
    emulator: WiiUEmulator,
    driveConnection: DriveConnection,
    onSendBackup: (suspend (PickedTestFile) -> Unit)?,
    onRefresh: () -> Unit,
    onNotify: (String) -> Unit
) {
    val androidLibrary = com.cremacloud.core.getPlatformInfo().deviceType.isAndroid
    val available = install?.titles.orEmpty().filter { it.saves.isNotEmpty() }
    val (profileFavorite,toggleProfileFavorite)=rememberFavoriteProfile(install?.favoriteScopeId().orEmpty(),
        install?.profiles.orEmpty().map { it.id to it.name })
    val favorites = if (androidLibrary) androidSaveFavorites.collectAsState(emptySet()).value else emptySet()
    val scope = rememberCoroutineScope()
    var favoritesOnly by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(false) }
    var search by androidx.compose.runtime.saveable.rememberSaveable(install?.rootId) { mutableStateOf("") }
    val eligible = if (androidLibrary && favoritesOnly) available.filter {
        androidFavoriteKey(emulator, it.id) in favorites
    } else available
    val saves = remember(eligible, search) { searchSavedGames(eligible, search) }
    if (available.isNotEmpty()) {
        OutlinedTextField(search, { search = it }, Modifier.fillMaxWidth(),
            label = { Text(tr("ui_buscar_por_nombre_o_22d827d0")) }, singleLine = true,
            leadingIcon = { InteriorGlyph(InteriorIcon.BUSCAR, Modifier.size(20.dp), MaterialTheme.colorScheme.primary) })
    }
    if (androidLibrary && available.isNotEmpty()) {
        FilterChip(selected = favoritesOnly, onClick = { favoritesOnly = !favoritesOnly },
            label = { Text(tr("ui_favoritos_33b33259")) })
    }

    when {
        install == null -> EmptyState(
            title = tr("ui_emulador_no_configurado_655d8b41"),
            detail = tr("ui_en_emuladores_puedes_buscar_519d3b26")
        )

        search.isNotBlank() && eligible.isNotEmpty() && saves.isEmpty() ->
            EmptyState(tr("ui_sin_coincidencias_ff98e513"), tr("ui_prueba_con_otro_nombre_7fd0cc1a"))
        favoritesOnly && available.isNotEmpty() && saves.isEmpty() ->
            EmptyState(tr("ui_sin_partidas_favoritas_462cfc05"), tr("ui_abre_un_juego_y_a6ebf7a8"))
        saves.isEmpty() -> EmptyState(
            title = tr("ui_sin_guardados_330d6347"),
            detail = tr("ui_no_se_encontraron_partidas_a27f2461", install.location)
        )

        else -> {
            SectionLabel(tr("ui_juegos_con_partidas_guardadas_045823ea", saves.size))
            BoxWithConstraints(Modifier.fillMaxWidth()) {
                val wide = maxWidth >= 700.dp
                var selected by remember(install.rootId) { mutableStateOf<String?>(null) }
                val detail = saves.firstOrNull { it.id == selected } ?: saves.first()
                val render: @Composable (CemuTitle, Boolean) -> Unit = { title, detailPane ->
                    val key = androidFavoriteKey(emulator, title.id)
                    SaveRow(title, install, emulator, driveConnection, onSendBackup, onRefresh,
                        onNotify, detailPane, key in favorites,
                        if (androidLibrary) ({
                            scope.launch {
                                try { toggleAndroidSaveFavorite(key) }
                                catch (cancelled: CancellationException) { throw cancelled }
                                catch (_: Exception) { onNotify(tr("ui_no_se_pudo_guardar_6bacea09")) }
                            }
                        }) else null,profileFavorite=profileFavorite,onToggleProfileFavorite=toggleProfileFavorite)
                }
                if (wide) {
                    Row(horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            saves.forEach { title ->
                                Row(
                                    Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp))
                                        .background(if (title == detail) MaterialTheme.colorScheme.secondaryContainer
                                            else MaterialTheme.colorScheme.surface)
                                        .workspaceClickable { selected = title.id }.padding(10.dp),
                                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    SaveCover(saveDisplayName(title), title.productCode, automatic = true)
                                    Text(saveDisplayName(title), maxLines = 2, overflow = TextOverflow.Ellipsis)
                                }
                            }
                        }
                        Column(Modifier.weight(2f)) { render(detail, true) }
                    }
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        saves.forEach { render(it, false) }
                    }
                }
            }
        }
    }
}

@Composable
private fun SectionLabel(text: String) {
    Text(
        text = text,
        style = MaterialTheme.typography.labelMedium,
        color = MaterialTheme.colorScheme.onSurfaceVariant
    )
}

@Composable
internal fun EmptyState(title: String, detail: String) {
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(
            modifier = Modifier.padding(horizontal = 20.dp, vertical = 24.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            val palette = MaterialTheme.colorScheme
            Canvas(Modifier.size(58.dp).clip(RoundedCornerShape(18.dp)).background(palette.primaryContainer)) {
                val w = size.width
                val h = size.height
                val corner = androidx.compose.ui.geometry.CornerRadius(w * .07f)
                drawRoundRect(palette.primary, androidx.compose.ui.geometry.Offset(w * .24f, h * .31f),
                    androidx.compose.ui.geometry.Size(w * .30f, h * .18f), corner)
                drawRoundRect(palette.primary, androidx.compose.ui.geometry.Offset(w * .24f, h * .40f),
                    androidx.compose.ui.geometry.Size(w * .53f, h * .30f), corner)
                drawLine(palette.onPrimary, androidx.compose.ui.geometry.Offset(w * .37f, h * .55f),
                    androidx.compose.ui.geometry.Offset(w * .64f, h * .55f), strokeWidth = 2.dp.toPx(),
                    cap = androidx.compose.ui.graphics.StrokeCap.Round)
            }
            Text(title, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.SemiBold)
            Text(
                text = detail,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center
            )
        }
    }
}

/**
 * Fila de guardado: nombre del juego (o de la partida), perfiles y acciones.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun SaveRow(
    title: CemuTitle,
    install: CemuInstall,
    emulator: WiiUEmulator,
    driveConnection: DriveConnection,
    onSendBackup: (suspend (PickedTestFile) -> Unit)?,
    onRefresh: () -> Unit,
    onNotify: (String) -> Unit,
    detailPane: Boolean = false,
    favorite: Boolean = false,
    onToggleFavorite: (() -> Unit)? = null,
    profileFavorite:String?=null,
    onToggleProfileFavorite:((String)->Unit)?=null
) {
    val scope = rememberCoroutineScope()
    var busy by remember(install.rootId,title.id) { mutableStateOf(false) }
    var expanded by remember(install.rootId,title.id,detailPane) { mutableStateOf(detailPane) }
    val eligible=install.profilesWithSaves(title)
    val identities=eligible.map { it.id to it.name }
    var explicit by remember(install.rootId,title.id,title.saves,identities) { mutableStateOf(false) }
    var profile by remember(install.rootId,title.id,title.saves,identities) {
        mutableStateOf(eligible.singleOrNull()?.id ?: "common".takeIf { title.saves==listOf("common") }.orEmpty())
    }
    LaunchedEffect(profileFavorite,title.id,install.rootId,identities) {
        if(!explicit&&!busy&&eligible.any { it.id==profileFavorite })profile=profileFavorite.orEmpty()
    }
    val selectedIds=localSaveScope(profile,eligible,"common" in title.saves)
    var includeCommon by remember(install.rootId,title.id,profile) { mutableStateOf(false) }

    fun runSaveAction(error: String, action: suspend () -> Unit) {
        if (busy) return
        busy = true
        scope.launch {
            try {
                action()
            } catch (cancelled: CancellationException) {
                throw cancelled
            } catch (failure: Exception) {
                onNotify(failure.message ?: error)
            } finally {
                busy = false
            }
        }
    }

    fun runExportAction(error:String,action:suspend (ReceivedBackup)->Unit) {
        val confirmed=selectedIds.toSet()
        val shared=includeCommon&&"common" !in confirmed
        if(confirmed.isEmpty())return
        runSaveAction(error) {
            val backup=CemuSaves.extractGameProfiles(install,title,confirmed,shared)
            action(backup)
        }
    }

    var restoreTarget by remember(install.rootId,title.id,identities) { mutableStateOf<String?>(null) }
    restoreTarget?.let { target ->
        RestoreReceivedSaveDialog(
            title, target, install, onDismiss = { restoreTarget = null },
            onRestore = { backup, game, source ->
                restoreTarget = null
                runSaveAction(tr("ui_no_se_pudo_restaurar_51b00e96")) {
                    val previous = CemuSaves.restoreProfile(install, backup, listOf(game), source, target, false).firstOrNull()
                    onNotify(if (previous == null) tr("ui_guardado_restaurado_e4d75eee") else
                        tr("ui_guardado_restaurado_se_conservo_5ea683d0"))
                    onRefresh()
                }
            }
        )
    }

    fun profileLabel(id: String): String {
        if (id == "common") return tr("ui_datos_compartidos_446bdd11")
        val name = install.profiles.firstOrNull { it.id == id }?.name
        return if (name != null) "$name  ·  ${id.uppercase()}" else id.uppercase()
    }

    val displayName = remember(title.id, title.name) { saveDisplayName(title) }

    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(horizontal = 14.dp, vertical = 12.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth().workspaceClickable { expanded = !expanded },
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                SaveCover(displayName, title.productCode, automatic = true)
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    Text(
                        text = displayName,
                        style = MaterialTheme.typography.bodyLarge,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis
                    )
                    Text(
                        text = buildString {
                            append("ID ")
                            append(title.id.uppercase())
                            append("  ·  ")
                            append(if (title.saves.size == 1) tr("ui_guardado_28c94b9b") else tr("ui_guardados_5cad452a", title.saves.size))
                        },
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Text(
                    text = if (expanded) tr("ui_ocultar_4f58415a") else tr("ui_acciones_79bd0ed9"),
                    style = MaterialTheme.typography.labelMedium,
                    color = MaterialTheme.colorScheme.primary
                )
            }

            val latest = remember(driveConnection.received, title.id) {
                driveConnection.received.filter { it.issue == null && it.games.any { game -> game.id == title.id } }
                    .maxByOrNull { it.receivedAt }
            }
            if (latest != null) {
                val sources = latest.games.first { it.id == title.id }.profiles.filter { it.id != "common" }
                Text(tr("ui_ultimo_respaldo_local_0324a48b") + latest.receivedAt.take(10),
                    style = MaterialTheme.typography.bodySmall)
                if (sources.isNotEmpty()) Text(sources.joinToString { p -> "${p.displayName} · ${p.id}" },
                    style = MaterialTheme.typography.bodySmall)
            }
            if (!expanded) return@Column
            if (onToggleFavorite != null) {
                TextButton(onClick = onToggleFavorite, enabled = !busy) {
                    InteriorGlyph(InteriorIcon.PARTIDAS, Modifier.size(18.dp), MaterialTheme.colorScheme.primary)
                    Spacer(Modifier.size(6.dp))
                    Text(if (favorite) tr("ui_quitar_de_favoritos_42314278") else tr("ui_anadir_a_favoritos_392b3212"))
                }
            }

            if (busy) {
                Spacer(Modifier.height(10.dp))
                LinearProgressIndicator(Modifier.fillMaxWidth().height(2.dp))
            }

            Spacer(Modifier.height(10.dp))
            Text(
                text = tr("ui_perfil_seleccionado_0d57ab4a"),
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            Spacer(Modifier.height(6.dp))
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                eligible.forEach { account ->
                    val id=account.id
                    FilterChip(selected=profile==id,onClick={explicit=true;profile=id},enabled=!busy,
                        leadingIcon={ProfileChoicePortrait(account.portrait,account.displayName)},
                        label={Text(profileLabel(id)+(if(id==profileFavorite)" · "+tr("profile_scope_favorite")else ""))})
                }
                if(eligible.size>1)FilterChip(selected=profile==ALL_LOCAL_PROFILES,enabled=!busy,
                    onClick={explicit=true;profile=ALL_LOCAL_PROFILES},label={Text(tr("profile_scope_all",eligible.size))})
                if("common" in title.saves)FilterChip(selected=profile=="common",enabled=!busy,
                    onClick={explicit=true;profile="common"},label={Text(profileLabel("common"))})
            }
            val omitted=title.saves.count { id -> id!="common"&&eligible.none { it.id==id } }
            if(omitted>0)Text(tr("profile_scope_orphan",omitted),style=MaterialTheme.typography.bodySmall)
            if(selectedIds.isEmpty()) {
                Text(tr("ui_selecciona_el_perfil_de_7079afc6"))
                return@GlassSurface
            }
            if(profile==ALL_LOCAL_PROFILES)Text(eligible.joinToString { it.displayName+" · "+it.id },
                style=MaterialTheme.typography.bodySmall)
            if(onToggleProfileFavorite!=null&&eligible.any { it.id==profile })TextButton(enabled=!busy,
                onClick={onToggleProfileFavorite(profile)}) {
                Text(tr(if(profile==profileFavorite)"profile_scope_unfavorite" else "profile_scope_set_favorite"))
            }
            if (profile != "common" && "common" in title.saves) Row(verticalAlignment = Alignment.CenterVertically) {
                Checkbox(includeCommon, { includeCommon = it }, enabled = !busy)
                Text(tr("ui_incluir_tambien_los_datos_60aa72e8"))
            }
            Column(
                Modifier.fillMaxWidth().padding(top = 14.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                SectionLabel(tr("ui_enviar_o_compartir_ea849671"))
                SaveAction(
                    tr("ui_enviar_por_lan_26ee0746"),
                    if (onSendBackup == null) tr("ui_conecta_un_dispositivo_por_14716a19") else tr("ui_envia_una_copia_al_3bc56615"),
                    enabled = !busy && onSendBackup != null
                ) send@{
                    val sendBackup = onSendBackup ?: return@send
                    runExportAction(tr("ui_no_se_pudo_enviar_50e23670")) { backup ->
                        val game = checkNotNull(backup.games.firstOrNull()) { tr("ui_el_respaldo_no_contiene_b2299b17") }
                        driveConnection.sendBackupOverLan(backup, game, game.profiles.map { it.id }.toSet(), sendBackup)
                        onNotify(tr("ui_envio_por_lan_preparado_c6377c8f"))
                    }
                }
                SaveAction(
                    tr("ui_subir_a_google_drive_9b6e4455"),
                    if (driveConnection.account == null) tr("ui_vincula_google_drive_para_3f14c542") else tr("ui_crea_un_slot_en_220e4e6b"),
                    enabled = !busy && driveConnection.account != null && !driveConnection.busy
                ) {
                    runExportAction(tr("ui_no_se_pudo_subir_bc0956af")) { backup ->
                        driveConnection.uploadSaveToDrive(backup, emulator.label)
                        onNotify(tr("ui_subida_solicitada_consulta_el_667b8329"))
                        onRefresh()
                    }
                }
                SaveAction(tr("ui_compartir_zip_579fc030"), tr("ui_exporta_un_archivo_para_b124233f"), enabled = !busy) {
                    runExportAction(tr("ui_no_se_pudo_exportar_a22429d4")) { backup ->
                        driveConnection.loadReceived()
                        driveConnection.exportSaveZip(backup)
                    }
                }

                HorizontalDivider(Modifier.padding(vertical = 4.dp))
                SectionLabel(tr("ui_copias_y_restauracion_a9e8bdd8"))
                SaveAction(tr("ui_extraer_copia_db62af55"), tr("ui_guarda_una_copia_en_b2fa173e"), enabled = !busy, leadingActionIcon = InteriorIcon.COPIAR) {
                    runExportAction(tr("ui_no_se_pudo_extraer_e81f8f4c")) { backup ->
                        driveConnection.loadReceived()
                        onNotify(tr("ui_guardado_extraido_3648d62b", backup.name))
                        onRefresh()
                    }
                }
                SaveAction(tr("ui_sobrescribir_desde_recibidos_0c0b0f85"),
                    tr(if(selectedIds.size==1)"ui_elige_un_respaldo_compatible_771dc03a" else "profile_scope_restore_one"),
                    enabled=!busy&&selectedIds.size==1,restore=true) {
                    restoreTarget=selectedIds.singleOrNull()
                }
            }
        }
    }
}

@Composable
private fun SaveAction(
    title: String,
    detail: String,
    enabled: Boolean,
    restore: Boolean = false,
    leadingActionIcon: InteriorIcon? = null,
    onClick: () -> Unit
) {
    val colors = MaterialTheme.colorScheme
    val background = if (restore) colors.tertiaryContainer else colors.surface
    val foreground = if (restore) colors.onTertiaryContainer else colors.onSurface
    Surface(
        onClick = onClick,
        enabled = enabled,
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(12.dp),
        color = background,
        contentColor = foreground,
        border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant)
    ) {
        Row(
            Modifier.heightIn(min = 52.dp).padding(horizontal = 12.dp, vertical = 8.dp),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            val tone = if (enabled) foreground else foreground.copy(alpha = .66f)
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(title, style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.SemiBold, color = tone)
                Text(detail, style = MaterialTheme.typography.bodySmall, color = tone.copy(alpha = .86f))
            }
            if (restore) InteriorGlyph(InteriorIcon.RESTAURAR, Modifier.size(22.dp), tone)
            else if (leadingActionIcon != null) InteriorGlyph(leadingActionIcon, Modifier.size(20.dp), tone)
            else if (enabled) Canvas(Modifier.size(16.dp)) {
                val middle = androidx.compose.ui.geometry.Offset(size.width * .67f, size.height * .50f)
                val cap = androidx.compose.ui.graphics.StrokeCap.Round
                drawLine(tone, androidx.compose.ui.geometry.Offset(size.width * .36f, size.height * .21f),
                    middle, 1.5.dp.toPx(), cap)
                drawLine(tone, middle, androidx.compose.ui.geometry.Offset(size.width * .36f, size.height * .79f),
                    1.5.dp.toPx(), cap)
            }
        }
    }
}

@Composable
private fun RestoreReceivedSaveDialog(
    title: CemuTitle,
    target: String,
    install: CemuInstall,
    onDismiss: () -> Unit,
    onRestore: (ReceivedBackup, BackupGame, String) -> Unit
) {
    var backups by remember { mutableStateOf<List<ReceivedBackup>?>(null) }
    var error by remember { mutableStateOf<String?>(null) }
    var selection by remember { mutableStateOf<Triple<ReceivedBackup, BackupGame, String>?>(null) }
    var emulatorClosed by remember { mutableStateOf(false) }
    var compared by remember { mutableStateOf<Triple<ReceivedBackup, BackupGame, String>?>(null) }
    var comparison by remember { mutableStateOf<SaveVersionComparison?>(null) }
    var comparisonError by remember { mutableStateOf<String?>(null) }
    LaunchedEffect(selection, emulatorClosed, install.rootId) {
        compared = null
        comparison = null
        comparisonError = null
        val choice = selection ?: return@LaunchedEffect
        if (!emulatorClosed) return@LaunchedEffect
        try {
            comparison = CemuSaves.compareVersion(install, choice.first, choice.second, choice.third, target)
            compared = choice
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            comparisonError = failure.message ?: tr("ui_no_se_pudo_consultar_b25b5b31")
        }
    }
    LaunchedEffect(title.id, target) {
        try {
            backups = ReceivedBackups.list().filter { it.issue == null }.sortedByDescending { it.receivedAt }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            error = failure.message ?: tr("ui_no_se_pudo_consultar_b25b5b31")
        }
    }
    val choices = backups.orEmpty().flatMap { backup ->
        backup.games.filter { it.id.equals(title.id, ignoreCase = true) }.flatMap { game ->
            game.profiles.filter { (it.id == "common") == (target == "common") }.map { Triple(backup, game, it.id) }
        }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(tr("ui_save_version_history")) },
        text = {
            Column(
                Modifier.heightIn(max = 340.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text("${saveDisplayName(title)} · ${title.id.uppercase()}")
                Text(tr("ui_perfil_de_destino_se_da199feb", install.emulator.label, target.uppercase()),
                    style = MaterialTheme.typography.bodySmall)
                Text(tr("ui_save_safety_history_note"), style = MaterialTheme.typography.bodySmall)
                when {
                    error != null -> EmptyState(tr("ui_no_se_pudo_abrir_75f4307b"), error.orEmpty())
                    backups == null -> LinearProgressIndicator(Modifier.fillMaxWidth())
                    choices.isEmpty() -> EmptyState(tr("ui_sin_respaldos_compatibles_42a02df0"),
                        tr("ui_recibe_desde_lan_o_07b6e862"))
                    else -> choices.forEach { choice ->
                        val (backup, game, source) = choice
                        FilterChip(
                            modifier = Modifier.fillMaxWidth(),
                            selected = selection == choice,
                            onClick = { selection = choice },
                            label = {
                                Column(Modifier.padding(vertical = 6.dp)) {
                                    Text(backup.name)
                                    val sourceLabel = game.profiles.firstOrNull { it.id == source }?.name ?: source
                                    Text("$sourceLabel · $source", style = MaterialTheme.typography.bodySmall)
                                    Text("${backup.source} · ${com.cremacloud.testtransfer.displayBackupTransport(backup.transport)} · ${GoogleDrive.formatUploadTime(backup.receivedAt)}",
                                        style = MaterialTheme.typography.labelSmall)
                                    if (!backup.note.isNullOrBlank()) Text(backup.note, style = MaterialTheme.typography.labelSmall)
                                }
                            }
                        )
                    }
                }
                if (choices.isNotEmpty()) Row(verticalAlignment = Alignment.CenterVertically) {
                    Checkbox(emulatorClosed, { emulatorClosed = it })
                    Text(tr("ui_el_emulador_esta_cerrado_33ec22d6"))
                }
                if (selection != null && emulatorClosed) {
                    val diff = comparison
                    when {
                        comparisonError != null -> Text(comparisonError.orEmpty(), color = MaterialTheme.colorScheme.error)
                        compared != selection || diff == null -> {
                            Text(tr("ui_save_history_comparing"), style = MaterialTheme.typography.labelMedium)
                            LinearProgressIndicator(Modifier.fillMaxWidth())
                        }
                        else -> Text(tr("ui_save_history_difference", diff.added, diff.changed, diff.removed, diff.unchanged),
                            style = MaterialTheme.typography.bodySmall)
                    }
                }
            }
        },
        confirmButton = {
            TextButton(enabled = selection != null && emulatorClosed && compared == selection && comparison != null, onClick = {
                selection?.let { (backup, game, source) -> onRestore(backup, game, source) }
            }) { Text(tr("ui_sobrescribir_900add54")) }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text(tr("ui_cancelar_c111e0ab")) } }
    )
}

/**
 * Nombre del guardado. Si Cemu no guardó un nombre legible en `meta.xml`
 * usamos el código para no mostrar nunca una cadena vacía.
 */
private fun saveDisplayName(title: CemuTitle): String {
    val raw = title.name.trim()
    val looksLikeCode = raw.isEmpty() ||
        raw.equals(title.id, ignoreCase = true) ||
        raw.matches(Regex("(?i)[0-9a-f]{16}"))
    return if (looksLikeCode) tr("ui_juego_3aa9ffed", title.id.takeLast(8).uppercase()) else raw
}

/* ------------------------------------------------------------------- cuentas */

@Composable
private fun AccountsSection(
    accounts: List<AccountBackupSummary>,
    install: CemuInstall?,
    emulator: WiiUEmulator,
    driveConnection: DriveConnection,
    onSendBackup: (suspend (PickedTestFile) -> Unit)?,
    onRefresh: () -> Unit,
    onNotify: (String) -> Unit
) {
    val scope = rememberCoroutineScope()
    var busy by remember(install?.rootId) { mutableStateOf(false) }
    val identities=install?.profiles.orEmpty().map { it.id to it.name }
    val eligible=install?.profilesWithSaves().orEmpty()
    val (favorite,toggleFavorite)=rememberFavoriteProfile(install?.favoriteScopeId().orEmpty(),identities)
    var explicit by remember(install?.rootId,identities) { mutableStateOf(false) }
    var selected by remember(install?.rootId,identities) { mutableStateOf(eligible.singleOrNull()?.id) }
    LaunchedEffect(favorite,install?.rootId,identities) {
        if(!explicit&&!busy&&install?.profiles?.any { it.id==favorite }==true)selected=favorite
    }
    val selectedIds=if(selected==ALL_LOCAL_PROFILES)localSaveScope(selected,eligible)
        else localSaveScope(selected,install?.profiles.orEmpty())
    var common by remember(install?.rootId,selected,identities) { mutableStateOf(false) }
    var closed by remember(install?.rootId,selected,selectedIds,common) { mutableStateOf(false) }
    var reviewing by remember(install?.rootId) { mutableStateOf<AccountBackupSummary?>(null) }
    var directImport by remember { mutableStateOf<AccountBackupSummary?>(null) }
    directImport?.let { account -> DirectAccountImportDialog(account,onClose={directImport=null},onImported=onRefresh) }
    val review=reviewing
    if(review!=null && install!=null){
        var from by remember(review.backupId) { mutableStateOf(review.profiles.singleOrNull()?.id) }
        var to by remember(review.backupId,install.rootId) { mutableStateOf<String?>(null) }
        var offline by remember(review.backupId) { mutableStateOf(false) }
        AlertDialog(onDismissRequest={ if(!busy)reviewing=null },
            title={ Text(tr("profile_import_title")) },
            text={Column(Modifier.heightIn(max=340.dp).verticalScroll(rememberScrollState()),
                        verticalArrangement=Arrangement.spacedBy(8.dp)){
                Text(tr("profile_import_scope"))
                Text(review.title,style=MaterialTheme.typography.titleSmall)
                CemuChoice(tr("profile_from"),review.profiles.map { it.id to (it.displayName+" · "+it.id) },from,
                    portraits=review.profiles.associate { it.id to it.portrait },enabled=!busy){from=it;offline=false}
                CemuChoice(tr("profile_into",emulator.label),install.profiles.map { profile ->
                    profile.id to (profile.displayName+" · "+profile.id+
                        if(profile.id==favorite)" · "+tr("profile_scope_favorite")else "")
                },to,portraits=install.profiles.associate { it.id to it.portrait },enabled=!busy){to=it;offline=false}
                Text(install.location,style=MaterialTheme.typography.bodySmall)
                Row(verticalAlignment=Alignment.CenterVertically){
                    Checkbox(offline,{offline=it},enabled=!busy);Text(tr("ui_cerre_5bbe9760",emulator.label))
                }
            }},
            confirmButton={TextButton(enabled=!busy && offline && from!=null && to!=null,onClick={
                val source=from?:return@TextButton;val dest=to?:return@TextButton
                busy=true
                scope.launch {
                    try{
                        CemuSaves.importAccountAppearance(install,review.backupId,source,dest)
                        reviewing=null;onRefresh();onNotify(tr("profile_imported",emulator.label))
                    }catch(c:CancellationException){throw c}
                    catch(e:Exception){onNotify(e.message?:tr("profile_target_unavailable"))}
                    finally{busy=false}
                }
            }){Text(tr("profile_import_confirm"))}},
            dismissButton={TextButton(enabled=!busy,onClick={reviewing=null}){Text(tr("profile_import_back"))}}
        )
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
            Text(if(install==null)tr("ui_perfil_del_emulador_71501e9c") else tr("profile_scope_saved_profiles",emulator.label),
                style=MaterialTheme.typography.titleMedium)
            Text(tr("ui_se_conservan_el_nombre_98ca6025"))
            Text(tr("profile_scope_no_online"),style=MaterialTheme.typography.bodySmall,
                color=MaterialTheme.colorScheme.onSurfaceVariant)
            if (install == null || install.profiles.isEmpty()) {
                Text(tr("ui_busca_el_emulador_y_b825aa86"))
            } else {
                val options=install.profiles.map { p ->
                    p.id to ("${p.displayName} · ${p.id}"+
                        (if(p.id==install.activeProfileId)tr("ui_activa_103336a6")else "")+
                        (if(p.id==favorite)" · "+tr("profile_scope_favorite")else ""))
                }.toMutableList()
                if(eligible.size>1)options+=ALL_LOCAL_PROFILES to tr("profile_scope_all",eligible.size)
                CemuChoice(tr("ui_cuenta_de_origen_b7c24160"),options,selected,
                    portraits=install.profiles.associate { it.id to it.portrait },enabled=!busy){explicit=true;selected=it}
                if(selectedIds.isNotEmpty()) {
                    val games=install.titles.filter { game -> selectedIds.any { it in game.saves } }
                    val profile=install.profiles.singleOrNull { selectedIds.size==1&&it.id in selectedIds }
                    if(profile!=null) {
                        val mii=remember(profile.portrait){profile.portrait?.let { decodeImagePreviewOrNull(it,"mii.png","image/png") }}
                        if(mii!=null)MiiPortrait(mii,profile.displayName,Modifier.size(56.dp))
                        Text(profile.displayName,style=MaterialTheme.typography.titleMedium)
                        if(profile.id==install.activeProfileId)Text(tr("ui_cuenta_activa_ea3bd751"),color=MaterialTheme.colorScheme.primary)
                        TextButton(enabled=!busy,onClick={toggleFavorite(profile.id)}) {
                            Text(tr(if(profile.id==favorite)"profile_scope_unfavorite" else "profile_scope_set_favorite"))
                        }
                    }else {
                        Text(tr("profile_scope_all",selectedIds.size),style=MaterialTheme.typography.titleMedium)
                        Text(eligible.joinToString { it.displayName+" · "+it.id },style=MaterialTheme.typography.bodySmall)
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        InteriorGlyph(InteriorIcon.PARTIDAS, Modifier.size(21.dp), MaterialTheme.colorScheme.primary)
                        Text(tr("ui_juegos_7fc77141", games.size, install.location))
                    }
                    games.forEach { game ->
                        Surface(Modifier.fillMaxWidth(), shape = RoundedCornerShape(10.dp),
                            color = MaterialTheme.colorScheme.surfaceVariant) {
                            Column(Modifier.padding(10.dp)) {
                                Text(game.name, style = MaterialTheme.typography.titleSmall)
                                Text(game.id, style = MaterialTheme.typography.bodySmall)
                            }
                        }
                    }
                    if (games.any { "common" in it.saves }) Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(common, { common = it }, enabled = !busy)
                        Text(tr("ui_incluir_datos_compartidos_de_44e6b34c"))
                    }
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(closed, { closed = it }, enabled = !busy)
                        Text(tr("ui_cerre_5bbe9760", emulator.label))
                    }
                    fun export(send:Boolean) {
                        if(busy||!closed||games.isEmpty())return
                        val confirmed=selectedIds.toSet()
                        val shared=common
                        busy=true
                        scope.launch {
                            try {
                                // The receipt is already strictly limited to the explicit
                                // selected registered accounts; it contains save paths only.
                                val backup=CemuSaves.extractProfiles(install,confirmed,shared)
                                driveConnection.loadReceived()
                                if(send)driveConnection.sendBackupOverLan(backup,null,
                                    backup.games.flatMap { it.profiles }.mapTo(linkedSetOf()) { it.id },
                                    checkNotNull(onSendBackup))
                                onNotify(if (send) tr("ui_perfil_preparado_para_lan_d6ade8ad") else tr("ui_perfil_guardado_en_recibidos_f851282e"))
                                onRefresh()
                            } catch (e: CancellationException) { throw e }
                            catch (e: Exception) { onNotify(e.message ?: tr("ui_no_se_pudo_preparar_c060c967")) }
                            finally { busy = false }
                        }
                    }
                    val ready = closed && !busy && games.isNotEmpty()
                    if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
                    Button(enabled = ready, onClick = { export(false) }) { Text(tr("ui_guardar_perfil_en_recibidos_1f5717ca")) }
                    OutlinedButton(enabled = ready && onSendBackup != null, onClick = { export(true) }) { Text(tr("ui_enviar_perfil_por_lan_9d72b20a")) }
                }
            }

        }
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
            Text(tr("ui_restaurar_un_perfil_9f8c7f70"), style = MaterialTheme.typography.titleMedium)
            Text(tr("ui_en_recibidos_abre_una_f484e2c3"))
        }
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
            Text(tr("account_zip_received"), style = MaterialTheme.typography.titleMedium)
            Text(tr("account_zip_no_overwrite"), style = MaterialTheme.typography.bodySmall)
            OutlinedButton(enabled = !busy, onClick = {
                scope.launch {
                    busy = true
                    try {
                        val file = com.cremacloud.testtransfer.pickLocalTestFile() ?: return@launch
                        val backup = AccountBackups.importArchive(file.filename, file.bytes)
                        driveConnection.loadReceived()
                        onNotify(tr("account_zip_added", backup.name))
                        directImport=AccountBackups.list().singleOrNull { it.backupId==backup.id }
                    } catch (cancelled: CancellationException) {
                        throw cancelled
                    } catch (failure: Exception) {
                        onNotify(failure.message ?: tr("core_account_zip_missing"))
                    } finally { busy = false }
                }
            }) { Text(tr("account_zip_import")) }
            accounts.forEach { account ->
                Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        val portrait=remember(account.backupId,account.avatar){account.avatar?.let { decodeImagePreviewOrNull(it,"mii.png","image/png") }}
                        if(portrait!=null)MiiPortrait(portrait,account.accountName,Modifier.size(48.dp))
                        else InteriorGlyph(InteriorIcon.CUENTA, Modifier.size(24.dp), MaterialTheme.colorScheme.primary)
                        Text(account.accountName, style = MaterialTheme.typography.titleSmall)
                    }
                    Text(tr("ui_perfiles_d88d1a78", account.profiles.joinToString(", ") {
                        it.displayName.let { label -> if (it.id in label) label else label + " · " + it.id }
                    }), style = MaterialTheme.typography.bodySmall)
                    Button(enabled=!busy,onClick={directImport=account}){
                        Text(tr("account_direct_title"))
                    }
                    OutlinedButton(enabled=!busy && install?.profiles?.isNotEmpty()==true,onClick={reviewing=account}){
                        Text(tr("profile_import_title"))
                    }
                }
            }
        }
    }

}

/* ------------------------------------------------------------------- ajustes */

internal fun searchSavedGames(titles: List<CemuTitle>, query: String): List<CemuTitle> {
    val term = query.trim()
    if (term.isEmpty()) return titles
    return titles.filter {
        it.name.contains(term, ignoreCase = true) || it.id.contains(term, ignoreCase = true) ||
            it.productCode?.contains(term, ignoreCase = true) == true
    }
}
