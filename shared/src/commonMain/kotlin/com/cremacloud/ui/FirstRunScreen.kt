package com.cremacloud.ui

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.background
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.draw.clip
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.*
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

internal enum class SetupStep(val title: String) { FILES("Archivos"), LOOK("Apariencia"), SOUND("Sonido"), NOTCH("Notch"), EMULATORS("Emuladores"), REVIEW("Revisión") }

internal fun nextSetupStep(step: SetupStep, fromReview: Boolean): SetupStep =
    if (fromReview) SetupStep.REVIEW else SetupStep.entries.getOrElse(step.ordinal + 1) { SetupStep.REVIEW }

internal data class SetupChoices(
    val theme: CremaAppTheme, val style: ButtonStyle, val notch: Boolean, val expansion: Boolean,
    val effects: Boolean, val effectsVolume: Int, val music: Boolean, val musicVolume: Int,
    val hiddenIndicators: Set<NotchIndicator> = emptySet(),
    val individualDevices: Boolean = false
)

@Composable
internal fun FirstRunScreen(
    android: Boolean, initialTheme: CremaAppTheme, initialStyle: ButtonStyle,
    initialFolder: String?, initialSound: WorkspaceSoundPrefs? = null,
    initialNotch: NotchPreferences? = null, onExitPreview: (() -> Unit)? = null,
    onFinish: suspend (SetupChoices) -> Unit
) {
    var step by rememberSaveable { mutableStateOf(SetupStep.FILES.name) }
    var fromReview by rememberSaveable { mutableStateOf(false) }
    var themeName by rememberSaveable { mutableStateOf(initialTheme.storageValue) }
    var styleName by rememberSaveable { mutableStateOf(initialStyle.storageValue) }
    var folder by rememberSaveable { mutableStateOf(initialFolder) }
    var effects by rememberSaveable { mutableStateOf(initialSound?.effects ?: true) }
    var effectsVolume by rememberSaveable { mutableIntStateOf(initialSound?.effectsVolume ?: 65) }
    var music by rememberSaveable { mutableStateOf(initialSound?.music ?: false) }
    var musicVolume by rememberSaveable { mutableIntStateOf(initialSound?.musicVolume ?: 35) }
    var notch by rememberSaveable { mutableStateOf(initialNotch?.visible ?: true) }
    var expansion by rememberSaveable { mutableStateOf(initialNotch?.expandable ?: true) }
    var hiddenIndicators by rememberSaveable { mutableStateOf(ArrayList(initialNotch?.hidden.orEmpty().map { it.name })) }
    var individualDevices by rememberSaveable { mutableStateOf(initialNotch?.individualDevices ?: false) }
    var busy by remember { mutableStateOf(false) }
    var message by remember { mutableStateOf<String?>(null) }
    var emulators by remember { mutableStateOf<List<EmulatorInventory>>(emptyList()) }
    var guide by rememberSaveable { mutableIntStateOf(-1) }
    var hint by rememberSaveable { mutableStateOf(false) }
    val guideTried = remember { mutableStateListOf<NotchLesson>() }
    val scope = rememberCoroutineScope()
    val current = SetupStep.valueOf(step)
    val theme = CremaAppTheme.fromStored(themeName)
    val style = ButtonStyle.fromStored(styleName)
    val hidden = remember(hiddenIndicators) { NotchIndicator.entries.filter { it.name in hiddenIndicators }.toSet() }
    var musicUnavailable by remember { mutableStateOf(false) }
    val soundPrefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val cue: (WorkspaceCue) -> Unit = { effect ->
        if (effects) playWorkspaceCue(effect, workspaceGain(soundPrefs.masterVolume, effectsVolume))
    }
    WorkspaceMusicLoop(coffeeTimeTrack.takeIf { music }, workspaceGain(soundPrefs.masterVolume, musicVolume)) {
        musicUnavailable = it
    }
    val mockDevices = remember {
        listOf(
            DockDevice("lan-demo-1", "Wii U del salón", false, true, signalBars = 2, type = DeviceType.WIIU_APP, testable = true),
            DockDevice("lan-demo-2", "PC de escritorio", false, false, signalBars = 4, type = DeviceType.WINDOWS_CEMU, testable = true),
            DockDevice("wifi-demo-1", "Galaxy de ejemplo", false, false, wifi = true, signalBars = 3, type = DeviceType.ANDROID_CEMU, testable = true),
            DockDevice("wifi-demo-2", "Tablet de la cocina", false, false, wifi = true, signalBars = 1, type = DeviceType.ANDROID_TABLET, testable = true),
            DockDevice("wifi-demo-3", "Portátil de ejemplo", false, false, wifi = true, signalBars = 4, type = DeviceType.WINDOWS_CEMU, testable = true),
            DockDevice("usb-demo-1", "Celular por cable", true, false, type = DeviceType.ANDROID_CEMU, testable = true)
        )
    }
    val mockDownloads = remember(android) {
        val here = if (android) "Este Android" else "Este PC"
        listOf(
            setupTransfer("Zelda: Breath of the Wild", "Wii U del salón", here, "LAN", "Descargando", 62, 8_400_000),
            setupTransfer("Partida de Mario Kart 8", "Portátil de ejemplo", here, "Wi-Fi", "Descargando", 38, 5_100_000)
        )
    }
    val mockUploads = remember(android) {
        val here = if (android) "Este Android" else "Este PC"
        listOf(
            setupTransfer("Partida de Splatoon", here, "PC de escritorio", "LAN", "Enviando", 54, 10_200_000),
            setupTransfer("Capturas de Wii U", here, "Tablet de la cocina", "Wi-Fi", "Enviando", 21, 3_400_000)
        )
    }
    val density = androidx.compose.ui.platform.LocalDensity.current
    var notchHeaderPx by remember { mutableIntStateOf(0) }
    val showingNotch = current == SetupStep.NOTCH
    val notchSpace = if (showingNotch) with(density) { notchHeaderPx.toDp().coerceAtLeast(48.dp) } else 0.dp
    CompositionLocalProvider(LocalWorkspaceCue provides cue) {
    CremaAppTheme(theme = initialTheme, buttonStyle = initialStyle) {
        Surface(Modifier.fillMaxSize()) { Box(Modifier.fillMaxSize().safeContentPadding(), contentAlignment = Alignment.TopCenter) {
            Column(
                Modifier.padding(top = notchSpace).widthIn(max = 720.dp).fillMaxSize()
                    .padding(horizontal = if (android) 16.dp else 30.dp, vertical = 14.dp),
                verticalArrangement = Arrangement.spacedBy(9.dp), horizontalAlignment = Alignment.CenterHorizontally
            ) {
                FirstRunProgress(current, fromReview)
                if (onExitPreview != null) Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text("Modo de prueba", Modifier.weight(1f), style = MaterialTheme.typography.labelMedium)
                    TextButton(onClick = onExitPreview) { Text("Salir del asistente") }
                }
                if (current == SetupStep.LOOK) AppearanceSample(theme, style)
                AnimatedContent(
                    targetState = current, modifier = Modifier.weight(1f).fillMaxWidth(),
                    transitionSpec = {
                        val direction = if (targetState.ordinal >= initialState.ordinal) 1 else -1
                        (fadeIn(tween(175)) + slideInHorizontally(tween(220)) { direction * it / 16 }) togetherWith
                            (fadeOut(tween(120)) + slideOutHorizontally(tween(165)) { -direction * it / 22 })
                    }, label = "Paso de configuración"
                ) { page ->
                    Column(
                        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = 8.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        FirstRunHeading(page)
                        when (page) {
                            SetupStep.FILES -> SettingsCard("Carpeta de trabajo") {
                                Text(if (onExitPreview != null) "Esta prueba no cambia la carpeta ni sus permisos."
                                     else if (android) "Autoriza solo la carpeta de trabajo con el selector de Android."
                                     else "CreamCloud usa Documentos por defecto. Puedes elegir otra carpeta sin pedir permisos adicionales.")
                                Text(folder ?: "Elige una carpeta para continuar", color = MaterialTheme.colorScheme.primary)
                                if (onExitPreview == null) OutlinedButton(onClick = {
                                    message = null
                                    pickStorageFolderForApp { ok, _ -> if (ok) folder = firstRunStoragePath() }
                                }) { Text("Elegir carpeta") }
                            }
                            SetupStep.LOOK -> {
                                SettingsCard("Estilo y paleta") {
                                    BoxWithConstraints(Modifier.fillMaxWidth()) {
                                        val columns = if (maxWidth >= 570.dp) 2 else 1
                                        Column(verticalArrangement = Arrangement.spacedBy(9.dp)) {
                                            ButtonStyle.entries.chunked(columns).forEach { items ->
                                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                                    items.forEach { item -> Box(Modifier.weight(1f)) {
                                                        StyleOptionCard(item, item == style) { styleName = item.storageValue }
                                                    } }
                                                }
                                            }
                                            CremaAppTheme.entries.chunked(columns).forEach { items ->
                                                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                                    items.forEach { item -> Box(Modifier.weight(1f)) {
                                                        ThemeOptionCard(item, item == theme) { themeName = item.storageValue }
                                                    } }
                                                    repeat(columns - items.size) { Spacer(Modifier.weight(1f)) }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                            SetupStep.SOUND -> {
                                SetupVolume("Efectos de sonido", effects, { enabled ->
                                    effects = enabled
                                    if (enabled) cue(WorkspaceCue.ACCEPT)
                                }, effectsVolume, onVolumeFinished = { cue(WorkspaceCue.MOVE) },
                                    setVolume = { effectsVolume = it }) {
                                    TextButton(enabled = effectsVolume > 0 && soundPrefs.masterVolume > 0, cue = null,
                                        onClick = { cue(WorkspaceCue.ACCEPT) }) { Text("Probar efecto de Wii U") }
                                }
                                SetupVolume("Música", music, { music = it; cue(WorkspaceCue.ACCEPT) }, musicVolume,
                                    setVolume = { musicVolume = it }) {
                                    Text(if (musicUnavailable) "No se pudo reproducir Coffee Time." else coffeeTimeTrack.name,
                                        style = MaterialTheme.typography.bodySmall)
                                }
                                Text("La música comienza apagada.", style = MaterialTheme.typography.bodySmall)
                            }
                            SetupStep.NOTCH -> {
                                SettingsCard("Comportamiento") {
                                    SetupSwitch("Mostrar notch", notch) { notch = it }
                                    SetupSwitch("Permitir expansión", expansion, notch) { expansion = it }
                                    OutlinedButton(onClick = {
                                        if (guide < 0) guideTried.clear()
                                        hint = false
                                        guide = if (guide < 0) 0 else -1
                                    }) {
                                        Text(if (guide < 0) "Guía rápida del notch" else "Cerrar guía")
                                    }
                                    if (guide >= 0) {
                                        val cards = listOf("Abrir actividad" to "Prueba la flecha para abrir y cerrar el panel.",
                                            "Contadores" to "Las flechas distinguen envíos de descargas.",
                                            "Fijar" to "La chincheta fija lo que ves sin pausar una transferencia.",
                                            "Equipos" to "USB y LAN agrupan las conexiones.",
                                            "Avisos" to "La campana abre los avisos y cuenta los que faltan por ver.")
                                        Text("${guide + 1} de ${cards.size} · ${cards[guide].first}", style = MaterialTheme.typography.titleSmall)
                                        Text(cards[guide].second)
                                        if (NotchLesson.entries[guide] in guideTried) Text("✓ Probado", color = MaterialTheme.colorScheme.primary)
                                        TextButton(onClick = { hint = !hint }) { Text(if (hint) "Ocultar pista" else "Pedir pista") }
                                        if (hint) Text(listOf(
                                            "La flecha está al extremo del notch.",
                                            "Si no ves los contadores, abre el panel y elige Transferencias.",
                                            "El botón Fijar aparece junto a la transferencia activa.",
                                            "Abre el panel y toca Conexión para ver el equipo.",
                                            "La campana está junto al botón de abrir el panel."
                                        )[guide], style = MaterialTheme.typography.bodySmall)
                                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                            TextButton(onClick = { hint = false; guide-- }, enabled = guide > 0) { Text("Anterior") }
                                            TextButton(onClick = { hint = false; guide = if (guide == cards.lastIndex) -1 else guide + 1 }) { Text(if (guide == cards.lastIndex) "Terminar" else "Siguiente") }
                                        }
                                    }
                                }
                                SettingsCard("Qué se muestra") {
                                    SetupSwitch("Equipos por nombre", individualDevices, notch) { individualDevices = it }
                                    NotchIndicator.entries.forEach { item ->
                                        SetupSwitch(item.label, item !in hidden, notch) { visible ->
                                            hiddenIndicators = ArrayList(if (visible) hiddenIndicators - item.name else hiddenIndicators + item.name)
                                        }
                                    }
                                }
                            }
                            SetupStep.EMULATORS -> EmulatorInventoryCards(allowConfigure = onExitPreview == null, onInventory = { emulators = it })
                            SetupStep.REVIEW -> {
                                val files: @Composable () -> Unit = { SettingsCard("Archivos y emuladores") {
                                    SetupReview(SetupStep.FILES, folder.orEmpty()) { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.EMULATORS, emulators.mapNotNull { it.install?.emulator?.label }.joinToString().ifBlank { "Configurar más tarde" }) { fromReview = true; step = it.name }
                                } }
                                val experience: @Composable () -> Unit = { SettingsCard("Experiencia") {
                                    SetupReview(SetupStep.LOOK, "${style.displayName} · ${theme.displayName}") { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.SOUND, "Efectos ${if (effects) "$effectsVolume%" else "apagados"} · Música ${if (music) "$musicVolume%" else "apagada"}") { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.NOTCH, if (!notch) "Oculto" else if (expansion) "Visible y expandible" else "Compacto") { fromReview = true; step = it.name }
                                } }
                                BoxWithConstraints(Modifier.fillMaxWidth()) {
                                    if (maxWidth >= 570.dp) Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                        Box(Modifier.weight(1f)) { files() }
                                        Box(Modifier.weight(1f)) { experience() }
                                    } else Column(verticalArrangement = Arrangement.spacedBy(9.dp)) {
                                        files()
                                        experience()
                                    }
                                }
                            }
                        }
                    }
                }
                message?.let { Text(it, color = MaterialTheme.colorScheme.error, modifier = Modifier.fillMaxWidth()) }
                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)
                Row(Modifier.fillMaxWidth().padding(top = 2.dp), horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically) {
                    if (current != SetupStep.FILES || fromReview) TextButton(enabled = !busy, onClick = {
                        cue(WorkspaceCue.BACK)
                        step = (if (fromReview) SetupStep.REVIEW else SetupStep.entries[current.ordinal - 1]).name
                        fromReview = false; message = null
                    }) { Text("Atrás") } else Spacer(Modifier.width(1.dp))
                    Button(enabled = !busy && (current != SetupStep.FILES || onExitPreview != null || !folder.isNullOrBlank()), onClick = {
                        message = null
                        if (current != SetupStep.REVIEW) {
                            cue(WorkspaceCue.MOVE)
                            step = nextSetupStep(current, fromReview).name
                            fromReview = false
                        } else if (onExitPreview != null) {
                            cue(WorkspaceCue.ACCEPT)
                            onExitPreview()
                        } else scope.launch {
                            busy = true
                            try {
                                onFinish(SetupChoices(theme, style, notch, expansion, effects, effectsVolume, music, musicVolume, hidden, individualDevices))
                            } catch (cancel: CancellationException) { throw cancel }
                              catch (failure: Exception) { message = failure.message ?: "No se pudo guardar la configuración." }
                            finally { busy = false }
                        }
                    }) { Text(if (busy) "Preparando…" else if (current == SetupStep.REVIEW) (if (onExitPreview != null) "Terminar prueba" else "Guardar y abrir Inicio") else if (fromReview) "Volver a revisión" else "Continuar") }
                }
            }
            if (showingNotch) {
                WorkspaceNotchHost {
                    AppNotch(
                        dockTabs = true, onDesktopHeaderHeight = { notchHeaderPx = it },
                        preferences = if (guide < 0) NotchPreferences(notch, expansion, hidden, individualDevices) else NotchPreferences(),
                        driveUpload = null, notice = null,
                        backButton = null, connection = NotchConnection("LAN de ejemplo", "Un equipo conectado", NotchConnectionState.CONNECTED),
                        devices = mockDevices, simulatedDeviceTests = true,
                        localDeviceType = if (android) DeviceType.ANDROID_CEMU else DeviceType.WINDOWS_CEMU,
                        localDownload = null, driveDownload = null, coverDownloadCount = 0,
                        previewDownloads = mockDownloads, previewUploads = mockUploads,
                        activeCoverTitles = emptyList(), pendingLocalFiles = 1, retrying = false,
                        onOpenConnection = {}, onResumeConnection = null,
                        incidentCount = 2, driveLinked = false, onOpenIncidents = {},
                        onOpenFiles = {}, onOpenDrive = {}, onOpenCovers = {}, onOpenEmulator = {}, onOpenCover = {},
                        lesson = NotchLesson.entries.getOrNull(guide),
                        onLessonAction = { action ->
                            cue(when (action) {
                                NotchLesson.PIN -> WorkspaceCue.MARK
                                NotchLesson.EXPAND, NotchLesson.NOTICES -> WorkspaceCue.OPEN
                                NotchLesson.COUNTERS, NotchLesson.DEVICES -> WorkspaceCue.TAB
                            })
                            if (guide >= 0 && action !in guideTried) guideTried.add(action)
                        }
                    )
                }
            }
        }
        if (busy) CoffeeWelcome(replay = 0, theme = theme, buttonStyle = style, saving = true)
    } }
    }
}

@Composable
private fun FirstRunProgress(step: SetupStep, editing: Boolean) {
    val colors = MaterialTheme.colorScheme
    val total = SetupStep.entries.size
    val progress = "Paso ${step.ordinal + 1} de $total"
    Column(Modifier.fillMaxWidth().padding(bottom = 3.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically) {
            Text("CreamCloud", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
            CollectionLabel(if (editing) "Editando desde revisión" else progress)
        }
        Row(Modifier.fillMaxWidth().semantics { contentDescription = progress },
            horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            SetupStep.entries.forEach { stage ->
                val fill = when {
                    stage == step -> colors.primary
                    stage.ordinal < step.ordinal -> colors.primary.copy(alpha = .50f)
                    else -> colors.surfaceVariant
                }
                Box(Modifier.weight(1f).height(4.dp).clip(RoundedCornerShape(3.dp)).background(fill))
            }
        }
    }
}

@Composable
private fun FirstRunHeading(step: SetupStep) {
    val detail = when (step) {
        SetupStep.FILES -> "Elige dónde se guardarán tus partidas, cuentas y archivos."
        SetupStep.LOOK -> "El estilo y la paleta cambian la vista al instante."
        SetupStep.SOUND -> "Elige cómo quieres que suene CreamCloud."
        SetupStep.NOTCH -> "Configura qué quieres ver y pruébalo antes de continuar."
        SetupStep.EMULATORS -> "Busca tus emuladores y autoriza su carpeta si la necesitas."
        SetupStep.REVIEW -> "Revisa tus preferencias. Puedes editar un paso sin empezar de nuevo."
    }
    val icon = when (step) {
        SetupStep.FILES -> InteriorIcon.ARCHIVOS
        SetupStep.LOOK -> InteriorIcon.LAPIZ
        SetupStep.SOUND -> InteriorIcon.REPRODUCIR
        SetupStep.NOTCH -> InteriorIcon.EXPANDIR
        SetupStep.EMULATORS -> InteriorIcon.PARTIDAS
        SetupStep.REVIEW -> InteriorIcon.CONFIRMAR
    }
    WorkspaceSectionHeader(step.title, detail, icon)
}

@Composable
private fun SetupReview(step: SetupStep, value: String, onClick: (SetupStep) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(step.title, style = MaterialTheme.typography.titleSmall)
            Text(value, style = MaterialTheme.typography.bodySmall)
        }
        TextButton(onClick = { onClick(step) }) { Text("Editar ${step.title}") }
    }
}

@Composable
private fun SetupSwitch(label: String, enabled: Boolean, controlEnabled: Boolean = true, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(label, Modifier.weight(1f))
        Switch(checked = enabled, onCheckedChange = onChange, enabled = controlEnabled)
    }
}

@Composable
private fun SetupVolume(
    label: String, on: Boolean, toggle: (Boolean) -> Unit, volume: Int,
    onVolumeFinished: (() -> Unit)? = null, setVolume: (Int) -> Unit,
    extra: @Composable () -> Unit = {}
) {
    SettingsCard(label) {
        SetupSwitch("Activar $label", on, onChange = toggle)
        AnimatedVisibility(visible = on, enter = expandVertically() + fadeIn(), exit = shrinkVertically() + fadeOut()) {
            Column {
                Text("Volumen · $volume%")
                Slider(value = volume.toFloat(), onValueChange = { setVolume(it.toInt()) }, valueRange = 0f..100f,
                    onValueChangeFinished = onVolumeFinished)
                extra()
            }
        }
    }
}

private fun setupTransfer(
    name: String, origin: String, destination: String, transport: String,
    state: String, percent: Int, bytesPerSecond: Long
): DockTransferActivity = DockTransferActivity(
    name, origin, destination, "$transport · Simulación", state,
    TransferSample(percent * 1_000_000L, 100_000_000L, bytesPerSecond)
)
