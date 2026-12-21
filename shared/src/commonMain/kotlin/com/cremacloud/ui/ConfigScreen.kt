package com.cremacloud.ui

import com.cremacloud.core.WorkspaceCue

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.RadioButton
import androidx.compose.ui.draw.rotate
import androidx.compose.material3.Surface
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cremacloud.workspaceReadableInk
import com.cremacloud.WorkspaceDestination
import com.cremacloud.WorkspaceNavigationPrefs
import com.cremacloud.workspaceNavigation
import com.cremacloud.moveNavEntry
import cremacloud.shared.generated.resources.Res
import cremacloud.shared.generated.resources.cc_project_qr
import org.jetbrains.compose.resources.painterResource
import com.cremacloud.core.PlatformBackHandler
import com.cremacloud.core.clearCoverPreviewCache
import com.cremacloud.core.coverPreviewStorage
import com.cremacloud.core.CoverPreviewStorage
import com.cremacloud.core.coverStorageBreakdown
import com.cremacloud.core.CoverPlatformStorage
import com.cremacloud.core.listDownloadedCovers
import com.cremacloud.core.GameSystem
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun ConfigScreen(
    mobile: Boolean,
    onBack: () -> Unit,
    currentName: String,
    activeTheme: CremaAppTheme,
    uiMode: UiMode,
    onUiModeChange: (UiMode) -> Unit,
    receiveAlways: Boolean,
    receiveSession: Boolean,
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
    onReplaySetup: () -> Unit,
    onOpenEmulator: () -> Unit,
    onSave: (String) -> Unit,
    driveConnection: DriveConnection,
    onOpenDrive: () -> Unit,
    onNotify: (String) -> Unit
) {
    var route by rememberSaveable { mutableStateOf(PreferencePage.ROOT) }
    var name by rememberSaveable(currentName) { mutableStateOf(currentName) }
    val showLan by showLanAddressesPreference.collectAsState(false)
    val scope = rememberCoroutineScope()
    fun back() = when (route) {
        PreferencePage.ROOT -> onBack()
        PreferencePage.MUSIC -> route = PreferencePage.SOUND
        else -> route = PreferencePage.ROOT
    }
    WorkspaceRouteSound(route, returning = route == PreferencePage.ROOT || route == PreferencePage.SOUND)
    PlatformBackHandler(enabled = route != PreferencePage.ROOT) { back() }
    val pages = rememberSaveableStateHolder()
    val maxTravel = with(LocalDensity.current) { 38.dp.roundToPx() }
    val readingDirection = if (LocalLayoutDirection.current == LayoutDirection.Ltr) 1 else -1
    AnimatedContent(targetState = route, modifier = Modifier.fillMaxSize().clipToBounds(),
        transitionSpec = {
            val direction = if (targetState == PreferencePage.ROOT ||
                (initialState == PreferencePage.MUSIC && targetState == PreferencePage.SOUND)) -1 else 1
            workspacePanelMotion(direction * readingDirection, maxTravel, settings = true)
        }, label = "Sección de Ajustes") { page ->
        Column(Modifier.fillMaxSize()) {
        WorkspaceSectionHeader(page.title, page.detail, page.icon,
            Modifier.padding(top = 13.dp, bottom = 9.dp), onBack = ::back)
        if (page != PreferencePage.ROOT) CollectionLabel(
            if (page == PreferencePage.MUSIC) "Ajustes / Sonidos" else "Ajustes",
            Modifier.padding(bottom = 8.dp)
        )
        pages.SaveableStateProvider(page.name) {
            BoxWithConstraints(Modifier.fillMaxSize()) {
                val wide = !mobile && maxWidth >= 720.dp
                Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = 16.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    when (page) {
                        PreferencePage.ROOT -> {
                            val experience: @Composable () -> Unit = {
                                PreferencePanel("Experiencia", InteriorIcon.AJUSTES) {
                                    PreferenceLink("Personalización y temas", "Paletas, Sólido y Frutiger Aero.", InteriorIcon.LAPIZ, onOpenThemeSettings)
                                    PreferenceLink("Notch", "Contenido visible y comportamiento.", InteriorIcon.EXPANDIR) { route = PreferencePage.NOTCH }
                                    PreferenceLink("Sonidos", "Volumen general, efectos y música.", InteriorIcon.REPRODUCIR) { route = PreferencePage.SOUND }
                                    PreferenceLink("Barra de navegación", "Elige el orden y los accesos visibles.", InteriorIcon.INICIO) { route = PreferencePage.NAVIGATION }
                                    PreferenceLink("Carátulas", "Ve, busca y descarga carátulas por juego.", InteriorIcon.BIBLIOTECA, onOpenCovers)
                                    PreferenceSwitch("Carátulas inteligentes", "Descarga automáticamente si reconoce el juego en un respaldo.",
                                        smartDownload, onChange = onSmartDownloadChange)
                                    PreferenceLink("Emuladores", "Detecta emuladores y revisa el acceso a tus partidas.",
                                        InteriorIcon.PARTIDAS, onOpenEmulator)
                                }
                            }
                            val other: @Composable () -> Unit = {
                                PreferencePanel("Privacidad y recepción", InteriorIcon.LAN) {
                                    PreferenceSwitch("Ocultar IP por defecto", "Cada IP se puede mostrar por separado en LAN.", !showLan,
                                        onChange = { keepHidden -> scope.launch { setShowLanAddresses(!keepHidden) } })
                                    PreferenceLink("Archivos recibidos", "Regla de recepción, carpeta e historial.", InteriorIcon.RECIBIDOS) { route = PreferencePage.FILES }
                                }
                                PreferencePanel("Almacenamiento y proyecto", InteriorIcon.SD) {
                                    PreferenceLink("Caché y almacenamiento", "Preferencias, Google Drive y espacio usado por las carátulas.", InteriorIcon.SD) { route = PreferencePage.STORAGE }
                                    if (mobile) PreferenceLink("Actualizaciones", "Busca versiones nuevas de CreamCloud.", InteriorIcon.RECIBIDOS) { route = PreferencePage.UPDATES }
                                    PreferenceLink("Sobre nosotros", "Acerca de, agradecimientos, licencia y términos.", InteriorIcon.INFO) { route = PreferencePage.ABOUT }
                                }
                            }
                            if (wide) Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Box(Modifier.weight(1f)) { experience() }
                                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(12.dp)) { other() }
                            } else {
                                experience()
                                other()
                            }
                            PreferencePanel("Dispositivo y servicios", InteriorIcon.PC) {
                                PreferenceLink("Dispositivo", "Nombre visible y modo de interfaz.", InteriorIcon.PC) { route = PreferencePage.DEVICE }
                                PreferenceLink("Google Drive", "Gestiona tu cuenta vinculada.", InteriorIcon.NUBE) { route = PreferencePage.DRIVE }
                            }
                            PreferencePanel("Asistente", InteriorIcon.INICIO) {
                                PreferenceLink("Volver al asistente", "Prueba la primera apertura sin cambiar tus datos.",
                                    InteriorIcon.INICIO, onReplaySetup)
                            }
                        }
                        PreferencePage.UPDATES -> AppUpdatesPanel(mobile)
                        PreferencePage.NOTCH -> WorkspaceNotchSettings(wide)
                        PreferencePage.NAVIGATION -> NavigationPreferences(mobile)
                        PreferencePage.SOUND -> WorkspaceSoundsSettings(wide) { route = PreferencePage.MUSIC }
                        PreferencePage.MUSIC -> WorkspaceMusicLibrarySettings()
                        PreferencePage.FILES -> IncomingFilePreferences(
                            always = receiveAlways, allowThisSession = receiveSession,
                            folder = storageFolderLabel, onRule = onReceiveAlwaysChange,
                            onPickFolder = onPickStorageFolder, onOpenFolder = onOpenSavesFolder,
                            onRescan = onRescanSharedFolder, onClear = onClearTransferHistory, onNotify = onNotify
                        )
                        PreferencePage.STORAGE -> StoragePreferences(
                            activeTheme, uiMode, storageFolderLabel, driveConnection, onOpenCovers,
                            onDriveSettings = { route = PreferencePage.DRIVE },
                            onReceived = { route = PreferencePage.FILES }
                        )
                        PreferencePage.ABOUT -> CreamCloudAbout()
                        PreferencePage.DRIVE -> {
                            PreferencePanel("Google Drive", InteriorIcon.NUBE) { DriveAccountControls(driveConnection, onOpenDrive) }
                        }
                        PreferencePage.DEVICE -> {
                            PreferencePanel("Identidad del equipo", if (mobile) InteriorIcon.CELULAR else InteriorIcon.PC) {
                                Row(Modifier.fillMaxWidth().padding(vertical = 5.dp),
                                    horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.CenterVertically) {
                                    PreferenceGlyph(if (mobile) InteriorIcon.CELULAR else InteriorIcon.PC, 44)
                                    Column(Modifier.weight(1f)) {
                                        Text(currentName.ifBlank { if (mobile) "Este Android" else "Este PC" },
                                            style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                                        SettingsDescription(if (mobile) "Android · Dispositivo local" else "PC · Dispositivo local")
                                    }
                                }
                                SettingsDescription("El nombre aparece cuando este equipo se conecta a otros dispositivos.")
                                OutlinedTextField(name, { name = it }, label = { Text("Nombre del dispositivo") },
                                    modifier = Modifier.fillMaxWidth(), singleLine = true)
                                Button(onClick = { onSave(name.trim()); onNotify("Nombre guardado") },
                                    enabled = name.isNotBlank() && name.trim() != currentName) { Text("Guardar nombre") }
                            }
                            PreferencePanel("Modo de interfaz", InteriorIcon.INICIO) {
                                IncomingRule("Simple", "Muestra las funciones esenciales sin los controles técnicos.", uiMode == UiMode.SIMPLE) {
                                    onUiModeChange(UiMode.SIMPLE)
                                }
                                IncomingRule("Avanzado", "Incluye herramientas de diagnóstico y más opciones de conexión.", uiMode == UiMode.ADVANCED) {
                                    onUiModeChange(UiMode.ADVANCED)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun IncomingFilePreferences(always: Boolean, allowThisSession: Boolean, folder: String?, onRule: (Boolean) -> Unit,
    onPickFolder: () -> Unit, onOpenFolder: () -> Boolean, onRescan: () -> Unit, onClear: () -> Unit, onNotify: (String) -> Unit) {
    var confirmHistory by rememberSaveable { mutableStateOf(false) }
    PreferencePanel("Regla de recepción", InteriorIcon.RECIBIDOS) {
        SettingsDescription("Cuando otro equipo te envía un archivo, CreamCloud aplica la regla que elijas aquí.")
        Column(Modifier.fillMaxWidth().selectableGroup(), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            IncomingRule("Preguntar siempre", "Tú decides si aceptas cada archivo.", !always && !allowThisSession) { onRule(false) }
            IncomingRule("Aceptar siempre", "Los archivos entrantes se guardan sin pedir confirmación.", always) { onRule(true) }
        }
        if (!always && allowThisSession) Text("La recepción automática está activa solo durante esta sesión.",
            style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
    }
    PreferencePanel("Carpeta de destino", InteriorIcon.ARCHIVOS) {
        Text(folder ?: "Carpeta predeterminada de CreamCloud", style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
        SettingsDescription("Aquí se guardan los archivos recibidos.")
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = onPickFolder) { Text("Elegir carpeta") }
            OutlinedButton(onClick = {
                if (!onOpenFolder()) onNotify("No se pudo abrir la carpeta de archivos recibidos.")
            }) { Text("Abrir carpeta") }
        }
    }
    PreferencePanel("Historial de transferencias", InteriorIcon.RESTAURAR) {
        SettingsDescription("Escanea la carpeta para volver a mostrar archivos recibidos. Limpiar el historial no borra los archivos.")
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { onRescan(); onNotify("Escaneando archivos recibidos.") }) { Text("Escanear carpeta") }
            TextButton(onClick = { confirmHistory = true }) { Text("Limpiar historial") }
        }
    }
    if (confirmHistory) AlertDialog(
        onDismissRequest = { confirmHistory = false },
        title = { Text("¿Limpiar historial?") },
        text = { Text("Se quitarán las entradas del historial, pero tus archivos descargados se conservan.") },
        confirmButton = { TextButton(onClick = {
            confirmHistory = false
            onClear()
            onNotify("Historial limpiado. Tus archivos se conservan.")
        }) { Text("Limpiar") } },
        dismissButton = { TextButton(onClick = { confirmHistory = false }) { Text("Cancelar") } }
    )
}

@Composable
private fun IncomingRule(title: String, detail: String, selected: Boolean, onSelect: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    val fill = if (selected) scheme.secondaryContainer else scheme.surface
    val ink = workspaceReadableInk(if (selected) scheme.onSecondaryContainer else scheme.onSurface, fill)
    val shape = RoundedCornerShape(12.dp)
    Surface(color = fill, contentColor = ink, shape = shape,
        border = BorderStroke(1.dp, if (selected) scheme.primary else scheme.outlineVariant)) {
        Row(Modifier.fillMaxWidth().selectable(selected, role = Role.RadioButton, onClick = workspaceSoundAction(if (selected) null else WorkspaceCue.TAB, onSelect))
            .padding(horizontal = 9.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            RadioButton(selected, onClick = null, modifier = Modifier.padding(4.dp))
            Column(Modifier.weight(1f)) {
                Text(title, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Bold)
                Text(detail, style = MaterialTheme.typography.labelSmall)
            }
        }
    }
}

private enum class PreferencePage(val title: String, val detail: String, val icon: InteriorIcon) {
    ROOT("Ajustes", "Personaliza tu espacio de trabajo.", InteriorIcon.AJUSTES),
    NOTCH("Notch", "Elige los indicadores y cómo se abre.", InteriorIcon.EXPANDIR),
    SOUND("Sonidos", "Controla el audio de CreamCloud, no el del equipo.", InteriorIcon.REPRODUCIR),
    MUSIC("Biblioteca de música", "Elige o añade una pista de tu equipo.", InteriorIcon.REPRODUCIR),
    NAVIGATION("Barra de navegación", "Elige los accesos, ordénalos u oculta la barra.", InteriorIcon.INICIO),
    FILES("Archivos recibidos", "Reglas, carpeta e historial.", InteriorIcon.RECIBIDOS),
    STORAGE("Caché y almacenamiento", "Preferencias, cuenta y espacio ocupado.", InteriorIcon.SD),
    UPDATES("Actualizaciones", "Busca paquetes publicados en GitHub.", InteriorIcon.RECIBIDOS),
    ABOUT("Sobre nosotros", "Acerca de Cream Cloud.", InteriorIcon.INFO),
    DEVICE("Dispositivo", "Identidad del equipo y modo de interfaz.", InteriorIcon.PC),
    DRIVE("Google Drive", "Administra la conexión con la nube.", InteriorIcon.NUBE)
}

@Composable
private fun NavigationPreferences(mobile: Boolean) {
    val defaults = remember(mobile) { WorkspaceNavigationPrefs(true, workspaceNavigation(mobile)) }
    val prefs by remember(mobile) { workspaceNavPreferences(mobile) }.collectAsState(defaults)
    val scope = rememberCoroutineScope()
    val colors = MaterialTheme.colorScheme
    val ink = workspaceReadableInk(colors.onSurface, colors.surface)
    PreferencePanel("Visibilidad", InteriorIcon.EXPANDIR) {
        PreferenceSwitch("Mostrar barra de navegación",
            if (mobile) "Barra inferior de Android." else "Barra lateral del PC.",
            prefs.visible) { scope.launch { setWorkspaceNavVisible(it) } }
        SettingsDescription("Si ocultas la barra o quitas Inicio o Ajustes, podrás seguir entrando desde el encabezado superior.")
    }
    PreferencePanel("Accesos en la barra", InteriorIcon.INICIO) {
        if (prefs.entries.isEmpty()) SettingsDescription("Aún no has añadido accesos.")
        prefs.entries.forEachIndexed { index, destination ->
            Row(Modifier.fillMaxWidth().padding(start = 3.dp), verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                PreferenceGlyph(destination.icon, size = 29)
                Text(destination.label, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
                IconButton(onClick = { scope.launch { editWorkspaceNav(mobile) { it.moveNavEntry(destination, -1) } } },
                    enabled = index > 0, modifier = Modifier.size(41.dp).semantics { contentDescription = "Subir ${destination.label}" }) {
                    InteriorGlyph(InteriorIcon.EXPANDIR, Modifier.size(16.dp).rotate(180f),
                        if (index > 0) ink else ink.copy(alpha = .38f))
                }
                IconButton(onClick = { scope.launch { editWorkspaceNav(mobile) { it.moveNavEntry(destination, 1) } } },
                    enabled = index < prefs.entries.lastIndex, modifier = Modifier.size(41.dp).semantics { contentDescription = "Bajar ${destination.label}" }) {
                    InteriorGlyph(InteriorIcon.EXPANDIR, Modifier.size(16.dp),
                        if (index < prefs.entries.lastIndex) ink else ink.copy(alpha = .38f))
                }
                IconButton(onClick = { scope.launch { editWorkspaceNav(mobile) { it - destination } } },
                    modifier = Modifier.size(41.dp).semantics { contentDescription = "Quitar ${destination.label} de la barra" }) {
                    InteriorGlyph(InteriorIcon.PAPELERA, Modifier.size(17.dp), ink)
                }
            }
            HorizontalDivider(color = colors.outlineVariant.copy(alpha = .52f))
        }
    }
    val available = WorkspaceDestination.entries.filterNot { it in prefs.entries }
    if (available.isNotEmpty()) PreferencePanel("Añadir accesos", InteriorIcon.AJUSTES) {
        available.forEach { destination ->
            PreferenceLink(destination.label, "Añadir a la barra", destination.icon) {
                scope.launch { editWorkspaceNav(mobile) { it + destination } }
            }
        }
    }
    OutlinedButton(onClick = { scope.launch { resetWorkspaceNav(mobile) } }) { Text("Restablecer barra") }
}

@Composable
internal fun PreferencePanel(title: String, icon: InteriorIcon, content: @Composable ColumnScope.() -> Unit) {
    val scheme = MaterialTheme.colorScheme
    GlassSurface(modifier = Modifier.fillMaxWidth(), shape = RoundedCornerShape(17.dp), containerColor = scheme.surface) {
        Column(Modifier.padding(if (title.length > 24) 12.dp else 13.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                InteriorGlyph(icon, Modifier.size(22.dp), workspaceReadableInk(scheme.onSurface, scheme.surface))
                Text(title, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold)
            }
            HorizontalDivider(color = scheme.outlineVariant)
            content()
        }
    }
}

@Composable
private fun PreferenceGlyph(icon: InteriorIcon, size: Int = 33) {
    val scheme = MaterialTheme.colorScheme
    Surface(shape = RoundedCornerShape(9.dp), color = scheme.secondaryContainer) {
        Box(Modifier.size(size.dp), contentAlignment = Alignment.Center) {
            InteriorGlyph(icon, Modifier.size((size / 2 + 4).dp),
                workspaceReadableInk(scheme.onSecondaryContainer, scheme.secondaryContainer))
        }
    }
}

@Composable
internal fun PreferenceLink(title: String, detail: String, icon: InteriorIcon, onClick: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    val interaction = remember { MutableInteractionSource() }
    val pressed by interaction.collectIsPressedAsState()
    val direction = if (LocalLayoutDirection.current == LayoutDirection.Ltr) 1f else -1f
    val travel by animateFloatAsState(if (pressed) 3f * direction else 0f, tween(115), label = "Pulsación de ajuste")
    Surface(onClick = workspaceSoundAction(WorkspaceCue.OPEN, onClick), color = scheme.surface, shape = RoundedCornerShape(9.dp),
        interactionSource = interaction) {
        Row(Modifier.fillMaxWidth().padding(horizontal = 5.dp, vertical = 6.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
            PreferenceGlyph(icon)
            Column(Modifier.weight(1f)) {
                Text(title, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.bodyMedium)
                if (detail.isNotEmpty()) Text(detail, color = scheme.onSurfaceVariant, style = MaterialTheme.typography.labelSmall)
            }
            Text(if (direction > 0) "›" else "‹",
                Modifier.graphicsLayer { translationX = travel.dp.toPx() },
                color = scheme.primary, style = MaterialTheme.typography.titleLarge)
        }
    }
    HorizontalDivider(color = scheme.outlineVariant.copy(alpha = .55f))
}

@Composable
internal fun PreferenceSwitch(title: String, detail: String, checked: Boolean, enabled: Boolean = true, onChange: (Boolean) -> Unit) {
    val scheme = MaterialTheme.colorScheme
    Row(Modifier.fillMaxWidth().padding(horizontal = 4.dp, vertical = 3.dp),
        horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
            Text(detail, color = scheme.onSurfaceVariant, style = MaterialTheme.typography.labelSmall)
        }
        Switch(checked = checked, enabled = enabled, onCheckedChange = onChange,
            modifier = Modifier.semantics { contentDescription = title })
    }
}

private data class StorageInventory(val saved: List<CoverPlatformStorage>, val previews: CoverPreviewStorage)
private fun storageSize(bytes: Long): String {
    val size = bytes.coerceAtLeast(0)
    fun unit(divisor: Long, label: String): String =
        "${size / divisor},${(size % divisor) * 10 / divisor} $label"
    return when {
        size >= 1_073_741_824L -> unit(1_073_741_824, "GB")
        size >= 1_048_576L -> unit(1_048_576, "MB")
        size >= 1024L -> unit(1024, "KB")
        else -> "$size B"
    }
}

@Composable
private fun StoragePreferences(
    theme: CremaAppTheme, mode: UiMode, folder: String?, drive: DriveConnection,
    onCovers: () -> Unit, onDriveSettings: () -> Unit, onReceived: () -> Unit
) {
    val style = LocalButtonStyle.current
    val sounds by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val notch by remember { notchPreferences }.collectAsState(NotchPreferences())
    val scope = rememberCoroutineScope()
    var inventory by remember { mutableStateOf<StorageInventory?>(null) }
    var status by remember { mutableStateOf<String?>(null) }
    var busy by remember { mutableStateOf(true) }
    var confirmCleanup by rememberSaveable { mutableStateOf(false) }
    suspend fun update(clean: Boolean = false) {
        busy = true
        status = null
        try {
            inventory = withContext(Dispatchers.IO) {
                if (clean) clearCoverPreviewCache()
                StorageInventory(coverStorageBreakdown(listDownloadedCovers()), coverPreviewStorage())
            }
            if (clean) status = if (inventory?.previews?.files == 0) "Vistas previas limpiadas. Tus carátulas descargadas se conservaron."
                else "Quedaron vistas previas en la caché."
        } catch (cancel: kotlinx.coroutines.CancellationException) { throw cancel }
          catch (_: Exception) { status = "No se pudo consultar todo el almacenamiento." }
        finally { busy = false }
    }
    LaunchedEffect(Unit) { update() }

    PreferencePanel("Configuraciones guardadas", InteriorIcon.AJUSTES) {
        SettingsDescription("Son preferencias de la app, no archivos temporales. Limpiar carátulas no las restablece.")
        StorageLine("Tema y estilo", "${theme.displayName} · ${style.displayName}")
        StorageLine("Modo de interfaz", if (mode == UiMode.SIMPLE) "Simple" else "Avanzado")
        StorageLine("Sonido", "${sounds.masterVolume}% general · " + if (sounds.effects) "${sounds.effectsVolume}% efectos" else "Efectos apagados")
        StorageLine("Música", if (sounds.music) "${workspaceSelectedTrack(sounds).name} · ${sounds.musicVolume}%" else "Apagada · ${sounds.library.size} pistas propias")
        val visible = NotchIndicator.entries.count(notch::shows)
        StorageLine("Notch", if (notch.visible) "$visible indicadores · " + if (notch.expandable) "Expandible" else "Compacto" else "Oculto")
    }
    PreferencePanel("Cuenta de Google Drive", InteriorIcon.NUBE) {
        val linked = drive.account != null
        StorageLine("Inicio de sesión", if (linked) "Cuenta vinculada" else "Sin cuenta vinculada")
        if (linked) drive.files?.let { StorageLine("Listado actual en memoria", "${it.size} elementos") }
        SettingsDescription(if (linked) "La sesión se conserva para Google Drive. Aquí no se muestran credenciales."
            else "CreamCloud no tiene una sesión de Google Drive guardada en este dispositivo.")
        PreferenceLink("Gestionar cuenta", "Abre los ajustes de vinculación de Google Drive.", InteriorIcon.CUENTA, onDriveSettings)
    }
    PreferencePanel("Carátulas y vistas previas", InteriorIcon.BIBLIOTECA) {
        SettingsDescription("Las carátulas descargadas y sus variantes ocupan almacenamiento. Solo las vistas previas son caché temporal.")
        if (busy) androidx.compose.material3.LinearProgressIndicator(Modifier.fillMaxWidth())
        inventory?.let { data ->
            StorageLine("Carátulas descargadas", "${data.saved.sumOf { it.titles }} juegos · ${storageSize(data.saved.sumOf { it.coverBytes })}")
            data.saved.forEach { row ->
                val label = if (row.system == GameSystem.DS) "DS · descargas anteriores" else row.system.labelEs
                StorageLine(label, "${row.titles} juegos · ${row.coverFiles} imágenes · ${storageSize(row.coverBytes)}")
                if (row.icons > 0) SettingsDescription("${row.icons} iconos de $label (no incluidos en el tamaño de las imágenes).")
            }
            StorageLine("Caché de vistas previas", "${data.previews.files} archivos · ${storageSize(data.previews.bytes)}")
        }
        status?.let { SettingsDescription(it) }
        if (!busy && inventory == null) OutlinedButton(onClick = { scope.launch { update() } }) { Text("Volver a consultar") }
        OutlinedButton(enabled = !busy && (inventory?.previews?.files ?: 0) > 0,
            onClick = { confirmCleanup = true }) { Text("Limpiar vistas previas") }
        PreferenceLink("Abrir Carátulas", "Gestiona las imágenes guardadas.", InteriorIcon.BIBLIOTECA, onCovers)
    }
    PreferencePanel("Carpeta de CreamCloud", InteriorIcon.ARCHIVOS) {
        StorageLine("Destino de archivos", folder ?: "Carpeta predeterminada")
        PreferenceLink("Archivos recibidos", "Abre o cambia la carpeta de destino.", InteriorIcon.RECIBIDOS, onReceived)
    }
    if (confirmCleanup) AlertDialog(
        onDismissRequest = { confirmCleanup = false },
        title = { Text("¿Limpiar vistas previas?") },
        text = { Text("No se borrarán tus carátulas descargadas, preferencias ni la sesión de Google Drive.") },
        confirmButton = { TextButton(onClick = { confirmCleanup = false; scope.launch { update(clean = true) } }) { Text("Limpiar") } },
        dismissButton = { TextButton(onClick = { confirmCleanup = false }) { Text("Cancelar") } }
    )
}

@Composable
private fun StorageLine(label: String, value: String) {
    Row(Modifier.fillMaxWidth().padding(vertical = 5.dp), horizontalArrangement = Arrangement.spacedBy(9.dp),
        verticalAlignment = Alignment.CenterVertically) {
        Text(label, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
        Text(value, Modifier.weight(1.2f), style = MaterialTheme.typography.bodySmall,
            textAlign = androidx.compose.ui.text.style.TextAlign.End, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
    HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = .55f))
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

@Composable
private fun CreamCloudAbout() {
    val uri = LocalUriHandler.current
    var section by rememberSaveable { mutableStateOf("Acerca de") }
    val sections = listOf(
        "Acerca de" to "Versión $CREAM_CLOUD_VERSION. Cream Cloud es un proyecto abierto y gratuito para transferir partidas y cuentas entre Wii U y sus emuladores. Puedes usar la red local o elegir Google Drive.",
        "Agradecimientos" to "Gracias a la comunidad de Wii U, Aroma, Tiramisu, Cemu, Pretendo Network, Protarium, Dumpling y GameTDB. Gracias también a quienes desarrollan SDL2, SDL_ttf, libpng, qrcodegen y Google Drive API.",
        "Licencia" to "Consulta los avisos de licencia del repositorio y de cada componente. Los efectos reutilizan Button Sounds de Josh Comeau (MIT). Cream Cloud no está afiliada a Nintendo, Pretendo ni Cemu.",
        "Términos de uso" to "Haz copias de seguridad antes de modificar partidas o perfiles. Usa únicamente archivos a los que tengas derecho. Vincular Google Drive es opcional."
    )
    PreferencePanel("Sobre Cream Cloud", InteriorIcon.INFO) {
        sections.forEach { (title, body) ->
            PreferenceLink(title, "", InteriorIcon.INFO) { section = if (section == title) "" else title }
            if (section == title) Column(Modifier.padding(horizontal = 7.dp, vertical = 7.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)) {
                SettingsDescription(body)
                if (title == "Acerca de") Row(horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically) {
                    Image(painterResource(Res.drawable.cc_project_qr), "Código QR del repositorio",
                        Modifier.size(76.dp))
                    OutlinedButton(onClick = {
                        runCatching { uri.openUri("https://github.com/CubyCuboy/Cream-Cloud") }
                    }) { Text("Proyecto en GitHub") }
                }
            }
        }
    }
}

@Composable
private fun WorkspaceNotchSettings(wide: Boolean) {
    val prefs by notchPreferences.collectAsState(NotchPreferences())
    val scope = rememberCoroutineScope()
    val behavior: @Composable () -> Unit = {
        PreferencePanel("Comportamiento", InteriorIcon.EXPANDIR) {
            PreferenceSwitch("Mostrar notch", "Al apagarlo queda solo la campana.", prefs.visible) { scope.launch { setNotchVisible(it) } }
            PreferenceSwitch("Permitir expansión", "Si lo desactivas, el notch permanece compacto.",
                prefs.visible && prefs.expandable, prefs.visible) { scope.launch { setNotchExpansion(it) } }
            PreferenceSwitch("Brillo de la campana", "No afecta al contador ni a la bandeja.",
                prefs.visible && prefs.bellGlow, prefs.visible) { scope.launch { setNotchBellGlow(it) } }
            SettingsDescription("Ocultar un indicador no detiene las transferencias ni desconecta los equipos.")
        }
    }
    val content: @Composable () -> Unit = {
        PreferencePanel("Qué se muestra", InteriorIcon.AVISOS) {
            PreferenceSwitch("Equipos por nombre", "Muestra los nombres en lugar de agruparlos.",
                prefs.visible && prefs.individualDevices, prefs.visible) { scope.launch { setNotchIndividualDevices(it) } }
            NotchIndicator.entries.forEach { option ->
                val detail = when (option) {
                    NotchIndicator.USB -> "Equipos conectados por cable."
                    NotchIndicator.LAN -> "Equipos conectados a tu red local."
                    NotchIndicator.UPLOAD -> "Número de subidas activas."
                    NotchIndicator.DOWNLOAD -> "Número de bajadas activas."
                    NotchIndicator.ACTIVITY -> "Nombre, progreso y chincheta."
                    NotchIndicator.NOTICES -> "Campana y avisos pendientes."
                }
                PreferenceSwitch(option.label, detail, prefs.visible && prefs.shows(option), prefs.visible) {
                    scope.launch { setNotchIndicator(option, it) }
                }
            }
        }
    }
    if (wide) Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Box(Modifier.weight(1f)) { behavior() }
        Box(Modifier.weight(1f)) { content() }
    } else { behavior(); content() }
}
