package com.cremacloud.ui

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
import com.cremacloud.core.ReceivedBackups
import com.cremacloud.core.WiiUEmulator
import com.cremacloud.core.chooseCemuFolder
import com.cremacloud.core.detectedEmulators
import com.cremacloud.testtransfer.PickedTestFile
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

/** Secciones de la pantalla del emulador. */
private enum class EmulatorSection(val title: String) {
    GUARDADOS("Guardados"),
    CUENTAS("Cuentas"),
    AJUSTES("Ajustes")
}

@Composable
internal fun EmulatorScreen(
    onGameIdentities: suspend (List<String>) -> Unit = {},
    startInSettings: Boolean = false,
    driveConnection: DriveConnection,
    onSendBackup: (suspend (PickedTestFile) -> Unit)?,
    onNotify: (String) -> Unit
) {
    val scope = rememberCoroutineScope()
    var options by remember { mutableStateOf<List<WiiUEmulator>>(emptyList()) }
    var section by rememberSaveable(startInSettings) {
        mutableStateOf(if (startInSettings) EmulatorSection.AJUSTES else EmulatorSection.GUARDADOS)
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
            accountBackups = AccountBackups.list()
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            status = failure.message ?: "No se pudo leer el emulador."
        } finally {
            busy = false
        }
    }

    LaunchedEffect(Unit) { refreshData() }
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
            label = "Secciones de Biblioteca"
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
    CollectionTabs(listOf("Guardados" to InteriorIcon.PARTIDAS, "Cuentas" to InteriorIcon.CUENTA,
        "Emuladores" to InteriorIcon.AJUSTES), current.ordinal, animatedSelection = true) { onSelect(EmulatorSection.entries[it]) }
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
            label = { Text("Buscar por nombre o código") }, singleLine = true,
            leadingIcon = { InteriorGlyph(InteriorIcon.BUSCAR, Modifier.size(20.dp), MaterialTheme.colorScheme.primary) })
    }
    if (androidLibrary && available.isNotEmpty()) {
        FilterChip(selected = favoritesOnly, onClick = { favoritesOnly = !favoritesOnly },
            label = { Text("Favoritos") })
    }

    when {
        install == null -> EmptyState(
            title = "Emulador no configurado",
            detail = "En Emuladores puedes buscar o autorizar la carpeta de partidas."
        )

        search.isNotBlank() && eligible.isNotEmpty() && saves.isEmpty() ->
            EmptyState("Sin coincidencias", "Prueba con otro nombre, código o identificador del juego.")
        favoritesOnly && available.isNotEmpty() && saves.isEmpty() ->
            EmptyState("Sin partidas favoritas", "Abre un juego y márcalo como favorito para verlo aquí.")
        saves.isEmpty() -> EmptyState(
            title = "Sin guardados",
            detail = "No se encontraron partidas de juegos detectados en ${install.location}. Si tus juegos están fuera de mlc01, abre su lista en el emulador y selecciona la carpeta que contiene sus datos."
        )

        else -> {
            SectionLabel("${saves.size} juegos con partidas guardadas")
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
                                catch (_: Exception) { onNotify("No se pudo guardar el favorito.") }
                            }
                        }) else null)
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
    onToggleFavorite: (() -> Unit)? = null
) {
    val scope = rememberCoroutineScope()
    var busy by remember(title.id) { mutableStateOf(false) }
    var expanded by remember(title.id, detailPane) { mutableStateOf(detailPane) }
    val profiles = remember(title.saves) { title.saves.filter { it != "common" } }
    var profile by remember(install.rootId, title.id, title.saves) {
        mutableStateOf(title.saves.singleOrNull().orEmpty())
    }
    var includeCommon by remember(install.rootId, title.id, profile) { mutableStateOf(false) }
    suspend fun extractPortable(): ReceivedBackup =
        CemuSaves.extractGame(install, title, profile, includeCommon)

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

    var restoreTarget by remember(title.id) { mutableStateOf<String?>(null) }
    restoreTarget?.let { target ->
        RestoreReceivedSaveDialog(
            title, target, emulator.label, onDismiss = { restoreTarget = null },
            onRestore = { backup, game, source ->
                restoreTarget = null
                runSaveAction("No se pudo restaurar el respaldo.") {
                    val previous = CemuSaves.restoreProfile(install, backup, listOf(game), source, target, false).firstOrNull()
                    onNotify(if (previous == null) "Guardado restaurado." else
                        "Guardado restaurado. Se conservó una copia del anterior.")
                    onRefresh()
                }
            }
        )
    }

    fun profileLabel(id: String): String {
        if (id == "common") return "Datos compartidos"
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
                            append(if (title.saves.size == 1) "1 guardado" else "${title.saves.size} guardados")
                        },
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Text(
                    text = if (expanded) "Ocultar" else "Acciones",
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
                Text("Último respaldo local · " + latest.receivedAt.take(10),
                    style = MaterialTheme.typography.bodySmall)
                if (sources.isNotEmpty()) Text(sources.joinToString { p -> "${p.name} · ${p.id}" },
                    style = MaterialTheme.typography.bodySmall)
            }
            if (!expanded) return@Column
            if (onToggleFavorite != null) {
                TextButton(onClick = onToggleFavorite, enabled = !busy) {
                    InteriorGlyph(InteriorIcon.PARTIDAS, Modifier.size(18.dp), MaterialTheme.colorScheme.primary)
                    Spacer(Modifier.size(6.dp))
                    Text(if (favorite) "Quitar de favoritos" else "Añadir a favoritos")
                }
            }

            if (busy) {
                Spacer(Modifier.height(10.dp))
                LinearProgressIndicator(Modifier.fillMaxWidth().height(2.dp))
            }

            Spacer(Modifier.height(10.dp))
            Text(
                text = "Perfil seleccionado",
                style = MaterialTheme.typography.labelMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            Spacer(Modifier.height(6.dp))
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                title.saves.forEach { id ->
                    FilterChip(
                        selected = profile == id,
                        onClick = { profile = id },
                        enabled = !busy,
                        label = { Text(profileLabel(id)) }
                    )
                }
            }

            if (profile.isEmpty()) {
                Text("Selecciona el perfil de origen.")
                return@GlassSurface
            }
            if (profile != "common" && "common" in title.saves) Row(verticalAlignment = Alignment.CenterVertically) {
                Checkbox(includeCommon, { includeCommon = it }, enabled = !busy)
                Text("Incluir también los datos compartidos al extraer")
            }
            Column(
                Modifier.fillMaxWidth().padding(top = 14.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                SectionLabel("Enviar o compartir")
                SaveAction(
                    "Enviar por LAN",
                    if (onSendBackup == null) "Conecta un dispositivo por LAN." else "Envía una copia al dispositivo conectado.",
                    enabled = !busy && onSendBackup != null
                ) send@{
                    val sendBackup = onSendBackup ?: return@send
                    runSaveAction("No se pudo enviar por LAN.") {
                        val backup = extractPortable()
                        val game = checkNotNull(backup.games.firstOrNull()) { "El respaldo no contiene una partida reconocible." }
                        driveConnection.sendBackupOverLan(backup, game, game.profiles.map { it.id }.toSet(), sendBackup)
                        onNotify("Envío por LAN preparado.")
                    }
                }
                SaveAction(
                    "Subir a Google Drive",
                    if (driveConnection.account == null) "Vincula Google Drive para subir partidas." else "Crea un slot en la nube.",
                    enabled = !busy && driveConnection.account != null && !driveConnection.busy
                ) {
                    runSaveAction("No se pudo subir el guardado.") {
                        val backup = extractPortable()
                        driveConnection.uploadSaveToDrive(backup, emulator.label)
                        onNotify("Subida solicitada. Consulta el progreso en el dock.")
                        onRefresh()
                    }
                }
                SaveAction("Compartir ZIP", "Exporta un archivo para copiarlo a otro dispositivo.", enabled = !busy) {
                    runSaveAction("No se pudo exportar el ZIP.") {
                        val backup = extractPortable()
                        driveConnection.loadReceived()
                        driveConnection.exportSaveZip(backup)
                    }
                }

                HorizontalDivider(Modifier.padding(vertical = 4.dp))
                SectionLabel("Copias y restauración")
                SaveAction("Extraer copia", "Guarda una copia en Recibidos.", enabled = !busy, leadingActionIcon = InteriorIcon.COPIAR) {
                    runSaveAction("No se pudo extraer el guardado.") {
                        val backup = extractPortable()
                        driveConnection.loadReceived()
                        onNotify("Guardado extraído: ${backup.name}")
                        onRefresh()
                    }
                }
                SaveAction("Sobrescribir desde Recibidos", "Elige un respaldo compatible para este perfil.",
                    enabled = !busy, restore = true) {
                    restoreTarget = profile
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
    emulatorName: String,
    onDismiss: () -> Unit,
    onRestore: (ReceivedBackup, BackupGame, String) -> Unit
) {
    var backups by remember { mutableStateOf<List<ReceivedBackup>?>(null) }
    var error by remember { mutableStateOf<String?>(null) }
    var selection by remember { mutableStateOf<Triple<ReceivedBackup, BackupGame, String>?>(null) }
    var emulatorClosed by remember { mutableStateOf(false) }
    LaunchedEffect(title.id, target) {
        try {
            backups = ReceivedBackups.list().filter { it.issue == null && it.transport != "Extraído del emulador" }
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (failure: Exception) {
            error = failure.message ?: "No se pudo consultar Recibidos."
        }
    }
    val choices = backups.orEmpty().flatMap { backup ->
        backup.games.filter { it.id.equals(title.id, ignoreCase = true) }.flatMap { game ->
            game.profiles.filter { (it.id == "common") == (target == "common") }.map { Triple(backup, game, it.id) }
        }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Sobrescribir guardado") },
        text = {
            Column(
                Modifier.heightIn(max = 340.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text("${saveDisplayName(title)} · ${title.id.uppercase()}")
                Text("$emulatorName · Perfil de destino: ${target.uppercase()}. Se guardará una copia de la partida actual.",
                    style = MaterialTheme.typography.bodySmall)
                when {
                    error != null -> EmptyState("No se pudo abrir Recibidos", error.orEmpty())
                    backups == null -> LinearProgressIndicator(Modifier.fillMaxWidth())
                    choices.isEmpty() -> EmptyState("Sin respaldos compatibles",
                        "Recibe desde LAN o Google Drive un respaldo con el mismo ID de juego.")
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
                                    Text("${backup.transport} · ${backup.receivedAt}", style = MaterialTheme.typography.labelSmall)
                                }
                            }
                        )
                    }
                }
                if (choices.isNotEmpty()) Row(verticalAlignment = Alignment.CenterVertically) {
                    Checkbox(emulatorClosed, { emulatorClosed = it })
                    Text("El emulador está cerrado.")
                }
            }
        },
        confirmButton = {
            TextButton(enabled = selection != null && emulatorClosed, onClick = {
                selection?.let { (backup, game, source) -> onRestore(backup, game, source) }
            }) { Text("Sobrescribir") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancelar") } }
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
    return if (looksLikeCode) "Juego ${title.id.takeLast(8).uppercase()}" else raw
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
    var busy by remember { mutableStateOf(false) }
    var selected by androidx.compose.runtime.saveable.rememberSaveable(install?.rootId) { mutableStateOf<String?>(null) }
    var common by remember(selected) { mutableStateOf(false) }
    var closed by remember(selected) { mutableStateOf(false) }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
            Text(if (install == null) "Perfil del emulador" else "Perfil completo de ${emulator.label}", style = MaterialTheme.typography.titleMedium)
            Text("Se conservan el nombre disponible, el ID de origen y las partidas. La cuenta local se elige al restaurar. No se transfiere el inicio de sesión.")
            if (install == null || install.profiles.isEmpty()) {
                Text("Busca el emulador y elige su carpeta de datos en Ajustes. Si falta un perfil, créalo en el emulador.")
            } else {
                if (!busy) CemuChoice("Cuenta de origen", install.profiles.map { p ->
                    p.id to ("${p.name} · ${p.id}" + if (p.id == install.activeProfileId) " · activa" else "")
                }, selected) { selected = it }
                val id = selected
                if (id != null) {
                    val games = install.titles.filter { id in it.saves }
                    val profile = install.profiles.firstOrNull { it.id == id }
                    Text(profile?.name ?: id, style = MaterialTheme.typography.titleMedium)
                    if (install.activeProfileId == id) Text("Cuenta activa", color = MaterialTheme.colorScheme.primary)
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically) {
                        InteriorGlyph(InteriorIcon.PARTIDAS, Modifier.size(21.dp), MaterialTheme.colorScheme.primary)
                        Text("${games.size} juegos · ${install.location}")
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
                        Text("Incluir datos compartidos de los juegos indicados")
                    }
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(closed, { closed = it }, enabled = !busy)
                        Text("Cerré ${emulator.label}")
                    }
                    fun export(send: Boolean) {
                        if (busy) return
                        busy = true
                        scope.launch {
                            try {
                                val backup = CemuSaves.extractProfile(install, id, common)
                                driveConnection.loadReceived()
                                if (send) driveConnection.sendBackupOverLan(backup, null, emptySet(), checkNotNull(onSendBackup))
                                onNotify(if (send) "Perfil preparado para LAN." else "Perfil guardado en Recibidos.")
                                onRefresh()
                            } catch (e: CancellationException) { throw e }
                            catch (e: Exception) { onNotify(e.message ?: "No se pudo preparar el perfil.") }
                            finally { busy = false }
                        }
                    }
                    val ready = closed && !busy && games.isNotEmpty()
                    if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
                    Button(enabled = ready, onClick = { export(false) }) { Text("Guardar perfil en Recibidos") }
                    OutlinedButton(enabled = ready && onSendBackup != null, onClick = { export(true) }) { Text("Enviar perfil por LAN") }
                }
            }

        }
    }
    GlassSurface(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
            Text("Restaurar un perfil", style = MaterialTheme.typography.titleMedium)
            Text("En Recibidos abre una partida, elige Restaurar y selecciona Todo el perfil para incluir los demás juegos de esa cuenta.")
            accounts.forEach { account ->
                Text("${account.accountName} · Respaldo anterior sin partidas. Importa también el ZIP de partidas.")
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
