package com.cremacloud.ui

import com.cremacloud.core.tr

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
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.ui.semantics.Role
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
import kotlinx.coroutines.flow.first

internal enum class SetupStep(private val titleKey: String) { LANGUAGE("settings_language"), FILES("ui_archivos_9cc5b00d"), LOOK("ui_apariencia_4b819e3f"), SOUND("ui_sonido_cc8b7370"), NOTCH("ui_notch_4ed1f46b"), EMULATORS("ui_emuladores_157aabd0"), PRIVACY("p2_privacy"), DRIVE("ui_google_drive_07c2964c"), REVIEW("ui_revision_efb87a29");

    val title: String get() = tr(titleKey)
}

internal fun nextSetupStep(step: SetupStep, fromReview: Boolean): SetupStep =
    if (fromReview) SetupStep.REVIEW else SetupStep.entries.getOrElse(step.ordinal + 1) { SetupStep.REVIEW }

internal data class SetupChoices(
    val theme: CremaAppTheme, val style: ButtonStyle, val notch: Boolean, val expansion: Boolean,
    val effects: Boolean, val effectsVolume: Int, val music: Boolean, val musicVolume: Int,
    val hiddenIndicators: Set<NotchIndicator> = emptySet(),
    val individualDevices: Boolean = false,
    val language: LanguagePreference = LanguagePreference.SYSTEM,
    val appearanceMode: AppearanceMode = AppearanceMode.SYSTEM,
    val showLanAddresses: Boolean = false, val automaticUpdates: Boolean = true,
    val decoration: DecorationPrefs = DecorationPrefs()
)

@Composable
internal fun FirstRunScreen(
    android: Boolean, initialTheme: CremaAppTheme, initialStyle: ButtonStyle,
    initialFolder: String?, initialSound: WorkspaceSoundPrefs? = null,
    initialNotch: NotchPreferences? = null, initialAppearanceMode: AppearanceMode = AppearanceMode.SYSTEM,
    onExitPreview: (() -> Unit)? = null,
    onFinish: suspend (SetupChoices) -> Unit
) {
    val editExisting = onExitPreview != null
    val updateSession = LocalUpdateSession.current
    val initial by produceState<Triple<Map<String,String>, Boolean, Boolean>?>(null, editExisting) {
        val decoration=decorationPreferences.first()
        val values=(if(editExisting) emptyMap() else loadWizardDraft()).toMutableMap()
        if("wallpaper" !in values) values["wallpaper"]=decoration.wallpaper.stored
        if("panel" !in values) values["panel"]=decoration.panel.stored
        value = Triple(values, showLanAddressesPreference.first(), updateSession.settings.first().policy.automatic)
    }
    val seed = initial ?: return
    val draft = seed.first
    var showAddresses by rememberSaveable { mutableStateOf(draft["ip"]?.toBooleanStrictOrNull() ?: seed.second) }
    var automaticUpdates by rememberSaveable { mutableStateOf(draft["auto"]?.toBooleanStrictOrNull() ?: seed.third) }
    val drive = rememberDriveConnection()
    var step by rememberSaveable { mutableStateOf(restoreSetupStep(draft["step"], initialFolder).name) }
    var fromReview by rememberSaveable { mutableStateOf(false) }
    var preferenceName by rememberSaveable { mutableStateOf(draft["language"] ?: AppLocalization.preference.storageValue) }
    var appearanceModeName by rememberSaveable { mutableStateOf(draft["mode"] ?: initialAppearanceMode.storageValue) }
    var themeName by rememberSaveable { mutableStateOf(draft["theme"] ?: initialTheme.storageValue) }
    var styleName by rememberSaveable { mutableStateOf(draft["style"] ?: initialStyle.storageValue) }
    var wallpaperName by rememberSaveable { mutableStateOf(draft["wallpaper"] ?: "original") }
    var patternName by rememberSaveable { mutableStateOf(draft["panel"] ?: "none") }
    val decoration=DecorationPrefs(WorkspaceWallpaper.fromStored(wallpaperName),PanelPattern.fromStored(patternName))
    var folder by rememberSaveable { mutableStateOf(initialFolder) }
    var effects by rememberSaveable { mutableStateOf(draft["effects"]?.toBooleanStrictOrNull() ?: initialSound?.effects ?: true) }
    var effectsVolume by rememberSaveable { mutableIntStateOf(draft["effectVol"]?.toIntOrNull()?.coerceIn(0,100) ?: initialSound?.effectsVolume ?: 65) }
    var music by rememberSaveable { mutableStateOf(draft["music"]?.toBooleanStrictOrNull() ?: initialSound?.music ?: false) }
    var musicVolume by rememberSaveable { mutableIntStateOf(draft["musicVol"]?.toIntOrNull()?.coerceIn(0,100) ?: initialSound?.musicVolume ?: 35) }
    var notch by rememberSaveable { mutableStateOf(draft["notch"]?.toBooleanStrictOrNull() ?: initialNotch?.visible ?: true) }
    var expansion by rememberSaveable { mutableStateOf(draft["expand"]?.toBooleanStrictOrNull() ?: initialNotch?.expandable ?: true) }
    var hiddenIndicators by rememberSaveable { mutableStateOf(ArrayList(draft["hidden"]?.split(",")?.filter { it.isNotBlank() } ?: initialNotch?.hidden.orEmpty().map { it.name })) }
    var individualDevices by rememberSaveable { mutableStateOf(draft["individual"]?.toBooleanStrictOrNull() ?: initialNotch?.individualDevices ?: false) }
    var busy by remember { mutableStateOf(false) }
    var message by remember { mutableStateOf<String?>(null) }
    var emulators by remember { mutableStateOf<List<EmulatorInventory>>(emptyList()) }
    var guide by rememberSaveable { mutableIntStateOf(-1) }
    var hint by rememberSaveable { mutableStateOf(false) }
    val guideTried = remember { mutableStateListOf<NotchLesson>() }
    val scope = rememberCoroutineScope()
    val snapshot = mapOf("step" to step, "language" to preferenceName, "mode" to appearanceModeName,
        "theme" to themeName, "style" to styleName, "wallpaper" to wallpaperName, "panel" to patternName, "effects" to effects.toString(), "effectVol" to effectsVolume.toString(),
        "music" to music.toString(), "musicVol" to musicVolume.toString(), "notch" to notch.toString(),
        "expand" to expansion.toString(), "individual" to individualDevices.toString(),
        "hidden" to hiddenIndicators.joinToString(","), "ip" to showAddresses.toString(), "auto" to automaticUpdates.toString())
    LaunchedEffect(snapshot, editExisting) { if (!editExisting) saveWizardDraft(snapshot) }
    val current = SetupStep.valueOf(step)
    PlatformBackHandler(enabled = true) {
        if (!busy) when {
            fromReview -> { fromReview = false; step = SetupStep.REVIEW.name; message = null }
            current != SetupStep.LANGUAGE -> { step = SetupStep.entries[current.ordinal - 1].name; message = null }
            onExitPreview != null -> onExitPreview()
            else -> Unit // First use must reach Review; OS Home remains available.
        }
    }
    val languageChoice = LanguagePreference.fromStored(preferenceName)
    val effectiveLanguage = AppLocalization.language
    val appearanceMode = AppearanceMode.fromStored(appearanceModeName)
    SideEffect { AppLocalization.preview(languageChoice) }
    DisposableEffect(Unit) { onDispose { AppLocalization.preview(null) } }
    val theme = CremaAppTheme.fromStored(themeName)
    val style = ButtonStyle.fromStored(styleName)
    val hidden = remember(hiddenIndicators) { NotchIndicator.entries.filter { it.name in hiddenIndicators }.toSet() }
    var musicUnavailable by remember { mutableStateOf(false) }
    val soundPrefs by remember { workspaceSoundPreferences }.collectAsState(WorkspaceSoundPrefs())
    val cue: (WorkspaceCue) -> Unit = { effect ->
        if (effects) playWorkspaceCue(effect, workspaceGain(soundPrefs.masterVolume, effectsVolume), soundPrefs.effectBank)
    }
    WorkspaceMusicLoop(coffeeTimeTrack.takeIf { music }, workspaceGain(soundPrefs.masterVolume, musicVolume)) {
        musicUnavailable = it
    }
    val mockDevices = remember(effectiveLanguage) {
        listOf(
            DockDevice("lan-demo-1", tr("ui_wii_u_del_salon_5ebdbc5f"), false, true, signalBars = 2, type = DeviceType.WIIU_APP, testable = true),
            DockDevice("lan-demo-2", tr("ui_pc_de_escritorio_ca9814fd"), false, false, signalBars = 4, type = DeviceType.WINDOWS_CEMU, testable = true),
            DockDevice("wifi-demo-1", tr("ui_galaxy_de_ejemplo_64913719"), false, false, wifi = true, signalBars = 3, type = DeviceType.ANDROID_CEMU, testable = true),
            DockDevice("wifi-demo-2", tr("ui_tablet_de_la_cocina_3108eccb"), false, false, wifi = true, signalBars = 1, type = DeviceType.ANDROID_TABLET, testable = true),
            DockDevice("wifi-demo-3", tr("ui_portatil_de_ejemplo_3332baae"), false, false, wifi = true, signalBars = 4, type = DeviceType.WINDOWS_CEMU, testable = true),
            DockDevice("usb-demo-1", tr("ui_celular_por_cable_4240d0f1"), true, false, type = DeviceType.ANDROID_CEMU, testable = true)
        )
    }
    val mockDownloads = remember(android, effectiveLanguage) {
        val here = if (android) tr("ui_este_android_4eab3048") else tr("ui_este_pc_70d6c2b6")
        listOf(
            setupTransfer(tr("ui_zelda_breath_of_the_830711ad"), tr("ui_wii_u_del_salon_5ebdbc5f"), here, "LAN", tr("ui_descargando_3043e804"), 62, 8_400_000),
            setupTransfer(tr("ui_partida_de_mario_kart_113729d6"), tr("ui_portatil_de_ejemplo_3332baae"), here, tr("ui_wi_fi_780ff71c"), tr("ui_descargando_3043e804"), 38, 5_100_000)
        )
    }
    val mockUploads = remember(android, effectiveLanguage) {
        val here = if (android) tr("ui_este_android_4eab3048") else tr("ui_este_pc_70d6c2b6")
        listOf(
            setupTransfer(tr("ui_partida_de_splatoon_328ccc24"), here, tr("ui_pc_de_escritorio_ca9814fd"), "LAN", tr("ui_enviando_569978a7"), 54, 10_200_000),
            setupTransfer(tr("ui_capturas_de_wii_u_de01e526"), here, tr("ui_tablet_de_la_cocina_3108eccb"), tr("ui_wi_fi_780ff71c"), tr("ui_enviando_569978a7"), 21, 3_400_000)
        )
    }
    val density = androidx.compose.ui.platform.LocalDensity.current
    var notchHeaderPx by remember { mutableIntStateOf(0) }
    val showingNotch = current == SetupStep.NOTCH
    val notchSpace = if (showingNotch) with(density) { notchHeaderPx.toDp().coerceAtLeast(48.dp) } else 0.dp
    CompositionLocalProvider(LocalWorkspaceCue provides cue) {
    CremaAppTheme(theme = theme, buttonStyle = style, appearanceMode = appearanceMode, decoration=decoration) {
        Surface(Modifier.fillMaxSize()) { Box(Modifier.fillMaxSize().safeContentPadding(), contentAlignment = Alignment.TopCenter) {
            Column(
                Modifier.padding(top = notchSpace).widthIn(max = 720.dp).fillMaxSize()
                    .padding(horizontal = if (android) 16.dp else 30.dp, vertical = 14.dp),
                verticalArrangement = Arrangement.spacedBy(9.dp), horizontalAlignment = Alignment.CenterHorizontally
            ) {
                FirstRunProgress(current, fromReview)
                if (onExitPreview != null) Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text(tr("p2_edit_wizard"), Modifier.weight(1f), style = MaterialTheme.typography.labelMedium)
                    TextButton(enabled = !busy, onClick = onExitPreview) { Text(tr("ui_salir_del_asistente_7655942b")) }
                }
                if (current == SetupStep.LOOK) AppearanceSample(theme, style, mode = appearanceMode)
                AnimatedContent(
                    targetState = current, modifier = Modifier.weight(1f).fillMaxWidth(),
                    transitionSpec = {
                        val direction = if (targetState.ordinal >= initialState.ordinal) 1 else -1
                        (fadeIn(tween(175)) + slideInHorizontally(tween(220)) { direction * it / 16 }) togetherWith
                            (fadeOut(tween(120)) + slideOutHorizontally(tween(165)) { -direction * it / 22 })
                    }, label = tr("ui_paso_de_configuracion_c210ebfc")
                ) { page ->
                    Column(
                        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = 8.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        FirstRunHeading(page)
                        when (page) {
                            SetupStep.LANGUAGE -> SettingsCard(tr("settings_language")) {
                                Column(Modifier.fillMaxWidth().selectableGroup()) {
                                    LanguagePreference.entries.forEach { option ->
                                        val selected = languageChoice == option
                                        val enabled = AppLocalization.supports(option)
                                        Row(
                                            Modifier.fillMaxWidth().selectable(selected, enabled = enabled,
                                                role = Role.RadioButton, onClick = {
                                                    preferenceName = option.storageValue
                                                    AppLocalization.preview(option)
                                                }).padding(vertical = 10.dp),
                                            verticalAlignment = Alignment.CenterVertically,
                                            horizontalArrangement = Arrangement.spacedBy(12.dp)
                                        ) {
                                            RadioButton(selected, enabled = enabled, onClick = null)
                                            Column {
                                                Text(option.displayName, style = MaterialTheme.typography.titleMedium)
                                                if (option == LanguagePreference.SYSTEM)
                                                    Text(tr("language_system_detail"), style = MaterialTheme.typography.bodySmall)
                                            }
                                        }
                                    }
                                }
                            }
                            SetupStep.FILES -> SettingsCard(tr("ui_carpeta_de_trabajo_01b84b46")) {
                                Text(if (onExitPreview != null) tr("p2_existing_folder")
                                     else if (android) tr("ui_autoriza_solo_la_carpeta_f699761b")
                                     else tr("ui_creamcloud_usa_documentos_por_74e2f059"))
                                Text(folder ?: tr("ui_elige_una_carpeta_para_307b60ad"), color = MaterialTheme.colorScheme.primary)
                                if (onExitPreview == null) OutlinedButton(onClick = {
                                    message = null
                                    pickStorageFolderForApp { ok, _ -> if (ok) folder = firstRunStoragePath() }
                                }) { Text(tr("ui_elegir_carpeta_6df3874d")) }
                            }
                            SetupStep.LOOK -> {
                                SettingsCard(tr("appearance_mode_title")) {
                                    AppearanceModeSelector(appearanceMode) { appearanceModeName = it.storageValue }
                                }
                                SettingsCard(tr("ui_estilo_y_paleta_680dbcb6")) {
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
                                                        ThemeOptionCard(item, item == theme, appearanceMode = appearanceMode) { themeName = item.storageValue }
                                                    } }
                                                    repeat(columns - items.size) { Spacer(Modifier.weight(1f)) }
                                                }
                                            }
                                        }
                                    }
                                }
                                DecorationPicker(decoration) { wallpaperName=it.wallpaper.stored;patternName=it.panel.stored }
                            }
                            SetupStep.SOUND -> {
                                SetupVolume(tr("ui_efectos_de_sonido_24e936fc"), effects, { enabled ->
                                    effects = enabled
                                    if (enabled) cue(WorkspaceCue.ACCEPT)
                                }, effectsVolume, onVolumeFinished = { cue(WorkspaceCue.MOVE) },
                                    setVolume = { effectsVolume = it }) {
                                    TextButton(enabled = effectsVolume > 0 && soundPrefs.masterVolume > 0, cue = null,
                                        onClick = { cue(WorkspaceCue.ACCEPT) }) { Text(tr("ui_probar_efecto_de_wii_a86fe60c")) }
                                }
                                SetupVolume(tr("ui_musica_578afe0c"), music, { music = it; cue(WorkspaceCue.ACCEPT) }, musicVolume,
                                    setVolume = { musicVolume = it }) {
                                    Text(if (musicUnavailable) tr("ui_no_se_pudo_reproducir_05455167") else coffeeTimeTrack.name,
                                        style = MaterialTheme.typography.bodySmall)
                                }
                                Text(tr("ui_la_musica_comienza_apagada_6dfd3a1d"), style = MaterialTheme.typography.bodySmall)
                            }
                            SetupStep.NOTCH -> {
                                SettingsCard(tr("ui_comportamiento_c607194d")) {
                                    SetupSwitch(tr("ui_mostrar_notch_cf1f08be"), notch) { notch = it }
                                    SetupSwitch(tr("ui_permitir_expansion_7fc51fe3"), expansion, notch) { expansion = it }
                                    OutlinedButton(onClick = {
                                        if (guide < 0) guideTried.clear()
                                        hint = false
                                        guide = if (guide < 0) 0 else -1
                                    }) {
                                        Text(if (guide < 0) tr("ui_guia_rapida_del_notch_5c4df2c7") else tr("ui_cerrar_guia_9aedca94"))
                                    }
                                    if (guide >= 0) {
                                        val cards = listOf(tr("ui_abrir_actividad_0c5ebfdb") to tr("ui_prueba_la_flecha_para_05ffcd69"),
                                            tr("ui_contadores_63b46095") to tr("ui_las_flechas_distinguen_envios_bd2cd903"),
                                            tr("ui_fijar_af4f6e4d") to tr("ui_la_chincheta_fija_lo_8c5749c9"),
                                            tr("ui_equipos_6cdcea47") to tr("ui_usb_y_lan_agrupan_0f530d88"),
                                            tr("ui_avisos_1af940fa") to tr("ui_la_campana_abre_los_4bf2d514"))
                                        Text(tr("ui_de_46d19183", guide + 1, cards.size, cards[guide].first), style = MaterialTheme.typography.titleSmall)
                                        Text(cards[guide].second)
                                        if (NotchLesson.entries[guide] in guideTried) Text(tr("ui_probado_82f2e4d2"), color = MaterialTheme.colorScheme.primary)
                                        TextButton(onClick = { hint = !hint }) { Text(if (hint) tr("ui_ocultar_pista_af849ca0") else tr("ui_pedir_pista_e1b0115a")) }
                                        if (hint) Text(listOf(
                                            tr("ui_la_flecha_esta_al_69e0a86f"),
                                            tr("ui_si_no_ves_los_54cef859"),
                                            tr("ui_el_boton_fijar_aparece_01ff6ca7"),
                                            tr("ui_abre_el_panel_y_85a96555"),
                                            tr("ui_la_campana_esta_junto_b6781046")
                                        )[guide], style = MaterialTheme.typography.bodySmall)
                                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                            TextButton(onClick = { hint = false; guide-- }, enabled = guide > 0) { Text(tr("ui_anterior_d97f1097")) }
                                            TextButton(onClick = { hint = false; guide = if (guide == cards.lastIndex) -1 else guide + 1 }) { Text(if (guide == cards.lastIndex) tr("ui_terminar_d77b65c9") else tr("ui_siguiente_c4d83a3b")) }
                                        }
                                    }
                                }
                                SettingsCard(tr("ui_que_se_muestra_ae913fd8")) {
                                    SetupSwitch(tr("ui_equipos_por_nombre_a43cbffe"), individualDevices, notch) { individualDevices = it }
                                    NotchIndicator.entries.forEach { item ->
                                        SetupSwitch(item.label, item !in hidden, notch) { visible ->
                                            hiddenIndicators = ArrayList(if (visible) hiddenIndicators - item.name else hiddenIndicators + item.name)
                                        }
                                    }
                                }
                            }
                            SetupStep.EMULATORS -> EmulatorInventoryCards(allowConfigure = onExitPreview == null, onInventory = { emulators = it })
                            SetupStep.PRIVACY -> SettingsCard(tr("p2_privacy")) {
                                SetupSwitch(tr("ui_ocultar_ip_por_defecto_914ce9a1"), !showAddresses) { showAddresses = !it }
                                Text(tr("ui_cada_ip_se_puede_1be8ac0e"), style = MaterialTheme.typography.bodySmall)
                                SetupSwitch(tr("p2_auto"), automaticUpdates) { automaticUpdates = it }
                                Text(tr("p2_startup_privacy"), style = MaterialTheme.typography.bodySmall)
                            }
                            SetupStep.DRIVE -> SettingsCard(tr("ui_google_drive_07c2964c")) {
                                Text(tr("p2_drive_detail"))
                                if (drive.account != null) Text(tr("p2_linked"), color = MaterialTheme.colorScheme.primary)
                                else OutlinedButton(enabled = !drive.busy, onClick = drive::link) { Text(tr("p2_link")) }
                                if (drive.busy) LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                                if (drive.message.isNotBlank()) Text(drive.message, style = MaterialTheme.typography.bodySmall)
                            }
                            SetupStep.REVIEW -> {
                                val files: @Composable () -> Unit = { SettingsCard(tr("ui_archivos_y_emuladores_0424492b")) {
                                    SetupReview(SetupStep.LANGUAGE, languageChoice.displayName) { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.PRIVACY, tr(if (showAddresses) "p2_ip_on" else "p2_ip_off")) { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.DRIVE, tr(if (drive.account != null) "p2_linked" else "ui_configurar_mas_tarde_0511317b")) { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.FILES, folder.orEmpty()) { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.EMULATORS, emulators.mapNotNull { it.install?.emulator?.label }.joinToString().ifBlank { tr("ui_configurar_mas_tarde_0511317b") }) { fromReview = true; step = it.name }
                                } }
                                val experience: @Composable () -> Unit = { SettingsCard(tr("ui_experiencia_fbb04c1a")) {
                                    SetupReview(SetupStep.LOOK, "${style.displayName} · ${theme.displayName} · ${appearanceMode.displayName}") { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.SOUND, tr("ui_efectos_musica_1d0f629a", if (effects) "$effectsVolume%" else tr("ui_apagados_c34d85ca"), if (music) "$musicVolume%" else tr("ui_apagada_0aa2e92c"))) { fromReview = true; step = it.name }
                                    SetupReview(SetupStep.NOTCH, if (!notch) tr("ui_oculto_d5e7c4ef") else if (expansion) tr("ui_visible_y_expandible_6f4d6fd1") else tr("ui_compacto_a299f9f5")) { fromReview = true; step = it.name }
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
                    if (current != SetupStep.LANGUAGE || fromReview) TextButton(enabled = !busy, onClick = {
                        cue(WorkspaceCue.BACK)
                        step = (if (fromReview) SetupStep.REVIEW else SetupStep.entries[current.ordinal - 1]).name
                        fromReview = false; message = null
                    }) { Text(tr("ui_atras_0e715a72")) } else Spacer(Modifier.width(1.dp))
                    Button(enabled = !busy && (current != SetupStep.FILES || onExitPreview != null || !folder.isNullOrBlank()), onClick = {
                        message = null
                        if (current != SetupStep.REVIEW) {
                            cue(WorkspaceCue.MOVE)
                            step = nextSetupStep(current, fromReview).name
                            fromReview = false
                        } else scope.launch {
                            busy = true
                            try {
                                onFinish(SetupChoices(theme, style, notch, expansion, effects, effectsVolume, music, musicVolume,
                                    hidden, individualDevices, languageChoice, appearanceMode, showAddresses, automaticUpdates,decoration))
                            } catch (cancel: CancellationException) { throw cancel }
                              catch (failure: Exception) { message = failure.message ?: tr("ui_no_se_pudo_guardar_fc403c37") }
                            finally { busy = false }
                        }
                    }) { Text(if (busy) tr("ui_preparando_744d1b5d") else if (current == SetupStep.REVIEW) (if (onExitPreview != null) tr("p2_apply") else tr("ui_guardar_y_abrir_inicio_516cb43d")) else if (fromReview) tr("ui_volver_a_revision_6fedd7e2") else if (current == SetupStep.DRIVE && drive.account == null) tr("p2_skip_drive") else tr("ui_continuar_b8cb6f8b")) }
                }
            }
            if (showingNotch) {
                WorkspaceNotchHost {
                    AppNotch(
                        dockTabs = true, onDesktopHeaderHeight = { notchHeaderPx = it },
                        preferences = if (guide < 0) NotchPreferences(notch, expansion, hidden, individualDevices) else NotchPreferences(),
                        driveUpload = null, notice = null,
                        backButton = null, connection = NotchConnection(tr("ui_lan_de_ejemplo_6f03f1bc"), tr("ui_un_equipo_conectado_f7f691b5"), NotchConnectionState.CONNECTED),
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
        if (busy) CoffeeWelcome(replay = 0, theme = theme, buttonStyle = style, saving = true, appearanceMode = appearanceMode)
    } }
    }
}

@Composable
private fun FirstRunProgress(step: SetupStep, editing: Boolean) {
    val colors = MaterialTheme.colorScheme
    val total = SetupStep.entries.size
    val progress = tr("ui_paso_de_5ff38400", step.ordinal + 1, total)
    Column(Modifier.fillMaxWidth().padding(bottom = 3.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically) {
            Text(tr("ui_creamcloud_e6c7525f"), style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
            CollectionLabel(if (editing) tr("ui_editando_desde_revision_fea9a0e0") else progress)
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
        SetupStep.LANGUAGE -> tr("language_setup_detail")
        SetupStep.FILES -> tr("ui_elige_donde_se_guardaran_cab5a972")
        SetupStep.LOOK -> tr("ui_el_estilo_y_la_b9b2987b")
        SetupStep.SOUND -> tr("ui_elige_como_quieres_que_c1ce41f4")
        SetupStep.NOTCH -> tr("ui_configura_que_quieres_ver_4a1d4ad4")
        SetupStep.EMULATORS -> tr("ui_busca_tus_emuladores_y_d65cc148")
        SetupStep.PRIVACY -> tr("p2_privacy_detail")
        SetupStep.DRIVE -> tr("p2_optional")
        SetupStep.REVIEW -> tr("ui_revisa_tus_preferencias_puedes_55e28c3e")
    }
    val icon = when (step) {
        SetupStep.LANGUAGE -> InteriorIcon.INFO
        SetupStep.FILES -> InteriorIcon.ARCHIVOS
        SetupStep.LOOK -> InteriorIcon.LAPIZ
        SetupStep.SOUND -> InteriorIcon.REPRODUCIR
        SetupStep.NOTCH -> InteriorIcon.EXPANDIR
        SetupStep.EMULATORS -> InteriorIcon.PARTIDAS
        SetupStep.PRIVACY -> InteriorIcon.LAN
        SetupStep.DRIVE -> InteriorIcon.NUBE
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
        TextButton(onClick = { onClick(step) }) { Text(tr("ui_editar_2070b182", step.title)) }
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
        SetupSwitch(tr("ui_activar_d679ff7e", label), on, onChange = toggle)
        AnimatedVisibility(visible = on, enter = expandVertically() + fadeIn(), exit = shrinkVertically() + fadeOut()) {
            Column {
                Text(tr("ui_volumen_728f0543", volume))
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
    name, origin, destination, tr("ui_simulacion_ad011de2", transport), state,
    TransferSample(percent * 1_000_000L, 100_000_000L, bytesPerSecond)
)
