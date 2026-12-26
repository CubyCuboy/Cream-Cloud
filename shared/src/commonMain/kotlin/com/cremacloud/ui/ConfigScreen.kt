package com.cremacloud.ui

import com.cremacloud.core.WorkspaceCue
import com.cremacloud.core.LanguagePreference
import com.cremacloud.core.AppLocalization
import com.cremacloud.core.tr

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.layout.heightIn
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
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
        PreferencePage.MUSIC, PreferencePage.EFFECTS -> route = PreferencePage.SOUND
        else -> route = PreferencePage.ROOT
    }
    WorkspaceRouteSound(route, returning = route == PreferencePage.ROOT || route == PreferencePage.SOUND)
    PlatformBackHandler(enabled = route != PreferencePage.ROOT) { back() }
    val pages = rememberSaveableStateHolder()
    val maxTravel = with(LocalDensity.current) { 38.dp.roundToPx() }
    val readingDirection = if (LocalLayoutDirection.current == LayoutDirection.Ltr) 1 else -1
    val reduce by reducedMotionPreference.collectAsState(false)
    AnimatedContent(targetState = route, modifier = Modifier.fillMaxSize().clipToBounds(),
        transitionSpec = {
            val direction = if (targetState == PreferencePage.ROOT ||
                (initialState in setOf(PreferencePage.MUSIC,PreferencePage.EFFECTS) && targetState == PreferencePage.SOUND)) -1 else 1
            workspacePanelMotion(direction * readingDirection, maxTravel, settings = true,reduced=reduce)
        }, label = tr("ui_seccion_de_ajustes_c9d763a1")) { page ->
        // The updater owns its scroll viewport; don't nest it in the general Settings scroll.
        if (page == PreferencePage.UPDATES) {
            pages.SaveableStateProvider(page.name) { AppUpdatesPanel(mobile, ::back) }
        } else Column(Modifier.fillMaxSize()) {
        WorkspaceSectionHeader(page.title, page.detail, page.icon,
            Modifier.padding(top = 13.dp, bottom = 9.dp), onBack = ::back)
        if (page != PreferencePage.ROOT) CollectionLabel(
            if (page in setOf(PreferencePage.MUSIC,PreferencePage.EFFECTS)) tr("ui_ajustes_sonidos_2ccc62ac") else tr("ui_ajustes_9751f876"),
            Modifier.padding(bottom = 8.dp)
        )
        pages.SaveableStateProvider(page.name) {
            BoxWithConstraints(Modifier.fillMaxSize()) {
                val wide = !mobile && maxWidth >= 720.dp
                Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = 16.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    UnifiedSettingsPanel { when (page) {
                        PreferencePage.ROOT -> {
                            val experience: @Composable () -> Unit = {
                                PreferencePanel(tr("ui_experiencia_fbb04c1a"), InteriorIcon.AJUSTES) {
                                    PreferenceLink(tr("ui_personalizacion_y_temas_6594e45b"), tr("ui_paletas_solido_y_frutiger_945fa0b4"), InteriorIcon.LAPIZ, onOpenThemeSettings)
                                    PreferenceLink(tr("ui_notch_4ed1f46b"), tr("ui_contenido_visible_y_comportamiento_8e72cdb0"), InteriorIcon.EXPANDIR) { route = PreferencePage.NOTCH }
                                    PreferenceLink(tr("settings_language"), tr("settings_language_detail"), InteriorIcon.INFO) {
                                        route = PreferencePage.LANGUAGE
                                    }
                                    PreferenceLink(tr("ui_sonidos_2d17a568"), tr("ui_volumen_general_efectos_y_0ff220ff"), InteriorIcon.REPRODUCIR) { route = PreferencePage.SOUND }
                                    PreferenceSwitch(tr("decor_reduced_motion"),tr("decor_reduced_motion_detail"),reduce) { scope.launch{persistReducedMotion(it)} }
                                    PreferenceLink(tr("ui_barra_de_navegacion_ebf97f99"), tr("ui_elige_el_orden_y_0c5f6fd7"), InteriorIcon.INICIO) { route = PreferencePage.NAVIGATION }
                                    PreferenceLink(tr("ui_caratulas_b5f86887"), tr("ui_ve_busca_y_descarga_44d0d7c2"), InteriorIcon.BIBLIOTECA, onOpenCovers)
                                    PreferenceSwitch(tr("ui_caratulas_inteligentes_c6fe45b2"), tr("ui_descarga_automaticamente_si_reconoce_36b79db5"),
                                        smartDownload, onChange = onSmartDownloadChange)
                                    PreferenceLink(tr("ui_emuladores_157aabd0"), tr("ui_detecta_emuladores_y_revisa_163be5c6"),
                                        InteriorIcon.PARTIDAS, onOpenEmulator)
                                }
                            }
                            val other: @Composable () -> Unit = {
                                PreferencePanel(tr("ui_privacidad_y_recepcion_79921b1d"), InteriorIcon.LAN) {
                                    PreferenceSwitch(tr("ui_ocultar_ip_por_defecto_914ce9a1"), tr("ui_cada_ip_se_puede_1be8ac0e"), !showLan,
                                        onChange = { keepHidden -> scope.launch { setShowLanAddresses(!keepHidden) } })
                                    PreferenceLink(tr("ui_archivos_recibidos_6be8fcee"), tr("ui_regla_de_recepcion_carpeta_4ace7a5e"), InteriorIcon.RECIBIDOS) { route = PreferencePage.FILES }
                                }
                                PreferencePanel(tr("ui_almacenamiento_y_proyecto_dea7161a"), InteriorIcon.SD) {
                                    PreferenceLink(tr("ui_cache_y_almacenamiento_5e4feb61"), tr("ui_preferencias_google_drive_y_9dde4457"), InteriorIcon.SD) { route = PreferencePage.STORAGE }
                                    PreferenceLink(tr("ui_actualizaciones_e48d6440"), tr("ui_busca_versiones_nuevas_de_3177fa9b"), InteriorIcon.RECIBIDOS) { route = PreferencePage.UPDATES }
                                    PreferenceLink(tr("ui_sobre_nosotros_f4d4e9f6"), tr("ui_acerca_de_agradecimientos_licencia_b9f81588"), InteriorIcon.INFO) { route = PreferencePage.ABOUT }
                                }
                            }
                            if (wide) Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Box(Modifier.weight(1f)) { experience() }
                                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(12.dp)) { other() }
                            } else {
                                experience()
                                other()
                            }
                            PreferencePanel(tr("ui_dispositivo_y_servicios_8e2df050"), InteriorIcon.PC) {
                                PreferenceLink(tr("ui_dispositivo_bf8bd2d1"), tr("ui_nombre_visible_y_modo_652e631b"), InteriorIcon.PC) { route = PreferencePage.DEVICE }
                                PreferenceLink(tr("ui_google_drive_07c2964c"), tr("ui_gestiona_tu_cuenta_vinculada_4696ee2c"), InteriorIcon.NUBE) { route = PreferencePage.DRIVE }
                            }
                            PreferencePanel(tr("ui_asistente_39d53799"), InteriorIcon.INICIO) {
                                PreferenceLink(tr("ui_volver_al_asistente_1a617c9e"), tr("p2_wizard_detail"),
                                    InteriorIcon.INICIO, onReplaySetup)
                            }
                        }
                        PreferencePage.UPDATES -> Unit // separate viewport above
                        PreferencePage.NOTCH -> WorkspaceNotchSettings(wide)
                        PreferencePage.LANGUAGE -> LanguagePreferences()
                        PreferencePage.NAVIGATION -> NavigationPreferences(mobile)
                        PreferencePage.SOUND -> WorkspaceSoundsSettings({ route=PreferencePage.MUSIC },{ route=PreferencePage.EFFECTS })
                        PreferencePage.EFFECTS -> WorkspaceEffectSettings()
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
                            PreferencePanel(tr("ui_google_drive_07c2964c"), InteriorIcon.NUBE) { DriveAccountControls(driveConnection, onOpenDrive) }
                        }
                        PreferencePage.DEVICE -> {
                            PreferencePanel(tr("ui_identidad_del_equipo_4e8815c9"), if (mobile) InteriorIcon.CELULAR else InteriorIcon.PC) {
                                Row(Modifier.fillMaxWidth().padding(vertical = 5.dp),
                                    horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.CenterVertically) {
                                    PreferenceGlyph(if (mobile) InteriorIcon.CELULAR else InteriorIcon.PC, 44)
                                    Column(Modifier.weight(1f)) {
                                        Text(currentName.ifBlank { if (mobile) tr("ui_este_android_4eab3048") else tr("ui_este_pc_70d6c2b6") },
                                            style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                                        SettingsDescription(if (mobile) tr("ui_android_dispositivo_local_803991d7") else tr("ui_pc_dispositivo_local_b2e36d83"))
                                    }
                                }
                                SettingsDescription(tr("ui_el_nombre_aparece_cuando_ab38d766"))
                                OutlinedTextField(name, { name = it }, label = { Text(tr("ui_nombre_del_dispositivo_274d50f9")) },
                                    modifier = Modifier.fillMaxWidth(), singleLine = true)
                                Button(onClick = { onSave(name.trim()); onNotify(tr("ui_nombre_guardado_7084c94d")) },
                                    enabled = name.isNotBlank() && name.trim() != currentName) { Text(tr("ui_guardar_nombre_f0c6e6e0")) }
                            }
                            PreferencePanel(tr("ui_modo_de_interfaz_0abcabc2"), InteriorIcon.INICIO) {
                                IncomingRule(tr("ui_simple_de72ea9e"), tr("ui_muestra_las_funciones_esenciales_c45f5f7d"), uiMode == UiMode.SIMPLE) {
                                    onUiModeChange(UiMode.SIMPLE)
                                }
                                IncomingRule(tr("ui_avanzado_980a92c1"), tr("ui_incluye_herramientas_de_diagnostico_2723d429"), uiMode == UiMode.ADVANCED) {
                                    onUiModeChange(UiMode.ADVANCED)
                                }
                            }
                        }
                    } }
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
    PreferencePanel(tr("ui_regla_de_recepcion_f69830d4"), InteriorIcon.RECIBIDOS) {
        SettingsDescription(tr("ui_cuando_otro_equipo_te_a6a5d1b2"))
        Column(Modifier.fillMaxWidth().selectableGroup(), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            IncomingRule(tr("ui_preguntar_siempre_2e41f3d4"), tr("ui_tu_decides_si_aceptas_21adb6fb"), !always && !allowThisSession) { onRule(false) }
            IncomingRule(tr("ui_aceptar_siempre_2cf940b1"), tr("ui_los_archivos_entrantes_se_8cb4c62c"), always) { onRule(true) }
        }
        if (!always && allowThisSession) Text(tr("ui_la_recepcion_automatica_esta_eae62352"),
            style = MaterialTheme.typography.labelMedium, color = MaterialTheme.colorScheme.primary)
    }
    PreferencePanel(tr("ui_carpeta_de_destino_ca2599af"), InteriorIcon.ARCHIVOS) {
        Text(folder ?: tr("ui_carpeta_predeterminada_de_creamcloud_d2ea4b48"), style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
        SettingsDescription(tr("ui_aqui_se_guardan_los_10d3fde5"))
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = onPickFolder) { Text(tr("ui_elegir_carpeta_6df3874d")) }
            OutlinedButton(onClick = {
                if (!onOpenFolder()) onNotify(tr("ui_no_se_pudo_abrir_35352bb0"))
            }) { Text(tr("ui_abrir_carpeta_71afb608")) }
        }
    }
    PreferencePanel(tr("ui_historial_de_transferencias_49e49072"), InteriorIcon.RESTAURAR) {
        SettingsDescription(tr("ui_escanea_la_carpeta_para_e04929d6"))
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { onRescan(); onNotify(tr("ui_escaneando_archivos_recibidos_e435984a")) }) { Text(tr("ui_escanear_carpeta_ba6a94d6")) }
            TextButton(onClick = { confirmHistory = true }) { Text(tr("ui_limpiar_historial_7d3a8294")) }
        }
    }
    if (confirmHistory) AlertDialog(
        onDismissRequest = { confirmHistory = false },
        title = { Text(tr("ui_limpiar_historial_de1b9332")) },
        text = { Text(tr("ui_se_quitaran_las_entradas_e1641696")) },
        confirmButton = { TextButton(onClick = {
            confirmHistory = false
            onClear()
            onNotify(tr("ui_historial_limpiado_tus_archivos_efc3bf2c"))
        }) { Text(tr("ui_limpiar_f3b22578")) } },
        dismissButton = { TextButton(onClick = { confirmHistory = false }) { Text(tr("ui_cancelar_c111e0ab")) } }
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

private enum class PreferencePage(
    private val titleKey: String, private val detailKey: String, val icon: InteriorIcon
) {
    ROOT("preference_page_root_title", "preference_page_root_detail", InteriorIcon.AJUSTES),
    NOTCH("preference_page_notch_title", "preference_page_notch_detail", InteriorIcon.EXPANDIR),
    SOUND("preference_page_sound_title", "preference_page_sound_detail", InteriorIcon.REPRODUCIR),
    EFFECTS("effects_configure_actions","effects_configure_actions_detail",InteriorIcon.REPRODUCIR),
    MUSIC("preference_page_music_title", "preference_page_music_detail", InteriorIcon.REPRODUCIR),
    NAVIGATION("preference_page_navigation_title", "preference_page_navigation_detail", InteriorIcon.INICIO),
    FILES("preference_page_files_title", "preference_page_files_detail", InteriorIcon.RECIBIDOS),
    STORAGE("preference_page_storage_title", "preference_page_storage_detail", InteriorIcon.SD),
    UPDATES("preference_page_updates_title", "preference_page_updates_detail", InteriorIcon.RECIBIDOS),
    ABOUT("preference_page_about_title", "preference_page_about_detail", InteriorIcon.INFO),
    DEVICE("preference_page_device_title", "preference_page_device_detail", InteriorIcon.PC),
    DRIVE("preference_page_drive_title", "preference_page_drive_detail", InteriorIcon.NUBE),
    LANGUAGE("settings_language", "settings_language_detail", InteriorIcon.INFO);

    val title: String get() = tr(titleKey)
    val detail: String get() = tr(detailKey)
}

@Composable
private fun LanguagePreferences() {
    val scope = rememberCoroutineScope()
    val selected = AppLocalization.preference
    var saving by remember { mutableStateOf(false) }
    var saveFailed by remember { mutableStateOf(false) }
    PreferencePanel(tr("settings_language"), InteriorIcon.INFO) {
        Column(
            Modifier.fillMaxWidth().selectableGroup(),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            LanguagePreference.entries.forEach { option ->
                val active = selected == option
                val enabled = !saving && AppLocalization.supports(option)
                Row(
                    Modifier.fillMaxWidth()
                        .selectable(
                            selected = active,
                            enabled = enabled,
                            role = Role.RadioButton,
                            onClick = {
                                if (!active && !saving) {
                                    saving = true
                                    saveFailed = false
                                    scope.launch {
                                        try { saveFailed = !AppLocalization.choose(option) }
                                        finally { saving = false }
                                    }
                                }
                            }
                        ).padding(horizontal = 8.dp, vertical = 14.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    RadioButton(selected = active, enabled = enabled, onClick = null)
                    Column {
                        Text(
                            option.displayName,
                            style = MaterialTheme.typography.titleMedium,
                            color = MaterialTheme.colorScheme.onSurface.copy(alpha = if (enabled || saving) 1f else 0.45f)
                        )
                        if (option == LanguagePreference.SYSTEM) {
                            Text(tr("language_system_detail"), style = MaterialTheme.typography.bodySmall)
                        }
                    }
                }
            }
        }
        if (saveFailed) Text(tr("language_save_error"), color = MaterialTheme.colorScheme.error)
    }
}

@Composable
private fun NavigationPreferences(mobile: Boolean) {
    val defaults = remember(mobile) { WorkspaceNavigationPrefs(true, workspaceNavigation(mobile)) }
    val prefs by remember(mobile) { workspaceNavPreferences(mobile) }.collectAsState(defaults)
    val scope = rememberCoroutineScope()
    val colors = MaterialTheme.colorScheme
    val ink = workspaceReadableInk(colors.onSurface, colors.surface)
    PreferencePanel(tr("ui_visibilidad_18fdd7f5"), InteriorIcon.EXPANDIR) {
        PreferenceSwitch(tr("ui_mostrar_barra_de_navegacion_b9970cc0"),
            if (mobile) tr("ui_barra_inferior_de_android_fa164e88") else tr("ui_barra_lateral_del_pc_93cc70ec"),
            prefs.visible) { scope.launch { setWorkspaceNavVisible(it) } }
        SettingsDescription(tr("ui_si_ocultas_la_barra_fc0ce142"))
    }
    PreferencePanel(tr("ui_accesos_en_la_barra_b2ab1af4"), InteriorIcon.INICIO) {
        if (prefs.entries.isEmpty()) SettingsDescription(tr("ui_aun_no_has_anadido_55b0020c"))
        prefs.entries.forEachIndexed { index, destination ->
            Row(Modifier.fillMaxWidth().padding(start = 3.dp), verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                PreferenceGlyph(destination.icon, size = 29)
                Text(destination.label, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
                IconButton(onClick = { scope.launch { editWorkspaceNav(mobile) { it.moveNavEntry(destination, -1) } } },
                    enabled = index > 0, modifier = Modifier.size(41.dp).semantics { contentDescription = tr("ui_subir_90b6c8ce", destination.label) }) {
                    InteriorGlyph(InteriorIcon.EXPANDIR, Modifier.size(16.dp).rotate(180f),
                        if (index > 0) ink else ink.copy(alpha = .38f))
                }
                IconButton(onClick = { scope.launch { editWorkspaceNav(mobile) { it.moveNavEntry(destination, 1) } } },
                    enabled = index < prefs.entries.lastIndex, modifier = Modifier.size(41.dp).semantics { contentDescription = tr("ui_bajar_fc217308", destination.label) }) {
                    InteriorGlyph(InteriorIcon.EXPANDIR, Modifier.size(16.dp),
                        if (index < prefs.entries.lastIndex) ink else ink.copy(alpha = .38f))
                }
                IconButton(onClick = { scope.launch { editWorkspaceNav(mobile) { it - destination } } },
                    modifier = Modifier.size(41.dp).semantics { contentDescription = tr("ui_quitar_de_la_barra_bea12e11", destination.label) }) {
                    InteriorGlyph(InteriorIcon.PAPELERA, Modifier.size(17.dp), ink)
                }
            }
            HorizontalDivider(color = colors.outlineVariant.copy(alpha = .52f))
        }
    }
    val available = WorkspaceDestination.entries.filterNot { it in prefs.entries }
    if (available.isNotEmpty()) PreferencePanel(tr("ui_anadir_accesos_f04c0324"), InteriorIcon.AJUSTES) {
        available.forEach { destination ->
            PreferenceLink(destination.label, tr("ui_anadir_a_la_barra_4238db22"), destination.icon) {
                scope.launch { editWorkspaceNav(mobile) { it + destination } }
            }
        }
    }
    OutlinedButton(onClick = { scope.launch { resetWorkspaceNav(mobile) } }) { Text(tr("ui_restablecer_barra_64942f73")) }
}

internal val LocalUnifiedSettings=staticCompositionLocalOf { false }
@Composable internal fun UnifiedSettingsPanel(content: @Composable ColumnScope.()->Unit) {
    val scheme=MaterialTheme.colorScheme
    GlassSurface(Modifier.fillMaxWidth(),containerColor=scheme.surface) {
        CompositionLocalProvider(LocalUnifiedSettings provides true) {
            Column(Modifier.fillMaxWidth().padding(12.dp),verticalArrangement=Arrangement.spacedBy(16.dp),content=content)
        }
    }
}
@Composable
internal fun PreferencePanel(title: String, icon: InteriorIcon, content: @Composable ColumnScope.() -> Unit) {
    val scheme=MaterialTheme.colorScheme
    val section:@Composable ()->Unit={
        Column(Modifier.fillMaxWidth().padding(horizontal=5.dp,vertical=7.dp),verticalArrangement=Arrangement.spacedBy(8.dp)) {
            Row(Modifier.fillMaxWidth().padding(bottom=2.dp),verticalAlignment=Alignment.CenterVertically,
                horizontalArrangement=Arrangement.spacedBy(8.dp)) {
                InteriorGlyph(icon,Modifier.size(24.dp),scheme.primary)
                Text(title,style=MaterialTheme.typography.titleMedium,fontWeight=FontWeight.Bold,color=scheme.primary)
            }
            HorizontalDivider(color=scheme.outlineVariant)
            content()
        }
    }
    if(LocalUnifiedSettings.current) section() else GlassSurface(Modifier.fillMaxWidth(),containerColor=scheme.surface){section()}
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
    val focused by interaction.collectIsFocusedAsState()
    val hovered by interaction.collectIsHoveredAsState()
    val direction = if (LocalLayoutDirection.current == LayoutDirection.Ltr) 1f else -1f
    val travel by animateFloatAsState(if (pressed) 3f * direction else 0f, tween(115), label = tr("ui_pulsacion_de_ajuste_ac8724c8"))
    Surface(onClick = workspaceSoundAction(WorkspaceCue.OPEN, onClick), color = if(hovered||focused) scheme.surfaceContainerHigh else scheme.surface, shape = materialShape(RoundedCornerShape(9.dp)),
        border=if(focused) BorderStroke(2.dp,scheme.primary) else null, interactionSource = interaction) {
        Row(Modifier.fillMaxWidth().heightIn(min=48.dp).padding(horizontal = 5.dp, vertical = 7.dp),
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
    val play=LocalWorkspaceCue.current
    Row(Modifier.fillMaxWidth().heightIn(min=48.dp).toggleable(value=checked,enabled=enabled,role=Role.Switch){
            play(if(it) WorkspaceCue.MARK else WorkspaceCue.UNMARK);onChange(it)
        }.padding(horizontal=5.dp,vertical=6.dp),
        horizontalArrangement=Arrangement.spacedBy(8.dp),verticalAlignment=Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(title,style=MaterialTheme.typography.bodyMedium,fontWeight=FontWeight.SemiBold)
            if(detail.isNotBlank()) Text(detail,color=scheme.onSurfaceVariant,style=MaterialTheme.typography.labelSmall)
        }
        Switch(checked=checked,enabled=enabled,onCheckedChange=null)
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
            if (clean) status = if (inventory?.previews?.files == 0) tr("ui_vistas_previas_limpiadas_tus_60c8e0d1")
                else tr("ui_quedaron_vistas_previas_en_4bea4201")
        } catch (cancel: kotlinx.coroutines.CancellationException) { throw cancel }
          catch (_: Exception) { status = tr("ui_no_se_pudo_consultar_d1432737") }
        finally { busy = false }
    }
    LaunchedEffect(Unit) { update() }

    PreferencePanel(tr("ui_configuraciones_guardadas_f93d6b5e"), InteriorIcon.AJUSTES) {
        SettingsDescription(tr("ui_son_preferencias_de_la_aaa71e7a"))
        StorageLine(tr("ui_tema_y_estilo_a949b4d3"), "${theme.displayName} · ${style.displayName}")
        StorageLine(tr("ui_modo_de_interfaz_0abcabc2"), if (mode == UiMode.SIMPLE) tr("ui_simple_de72ea9e") else tr("ui_avanzado_980a92c1"))
        StorageLine(tr("ui_sonido_cc8b7370"), tr("ui_general_cd4cdaa8", sounds.masterVolume) + if (sounds.effects) tr("ui_efectos_81304b6a", sounds.effectsVolume) else tr("ui_efectos_apagados_77837a0f"))
        StorageLine(tr("ui_musica_578afe0c"), if (sounds.music) "${workspaceSelectedTrack(sounds)?.name ?: tr("music_system_empty")} · ${sounds.musicVolume}%" else tr("ui_apagada_pistas_propias_0b8e640c", sounds.library.size))
        val visible = NotchIndicator.entries.count(notch::shows)
        StorageLine(tr("ui_notch_4ed1f46b"), if (notch.visible) tr("ui_indicadores_1c3bbb76", visible) + if (notch.expandable) tr("ui_expandible_4c2e428d") else tr("ui_compacto_a299f9f5") else tr("ui_oculto_d5e7c4ef"))
    }
    PreferencePanel(tr("ui_cuenta_de_google_drive_a061b763"), InteriorIcon.NUBE) {
        val linked = drive.account != null
        StorageLine(tr("ui_inicio_de_sesion_b3e4ba24"), if (linked) tr("ui_cuenta_vinculada_8ea97d5c") else tr("ui_sin_cuenta_vinculada_1907355a"))
        if (linked) drive.files?.let { StorageLine(tr("ui_listado_actual_en_memoria_f7455199"), tr("ui_elementos_672575b5", it.size)) }
        SettingsDescription(if (linked) tr("ui_la_sesion_se_conserva_8500fa3f")
            else tr("ui_creamcloud_no_tiene_una_543a63a4"))
        PreferenceLink(tr("ui_gestionar_cuenta_61abfd6a"), tr("ui_abre_los_ajustes_de_3107be0e"), InteriorIcon.CUENTA, onDriveSettings)
    }
    PreferencePanel(tr("ui_caratulas_y_vistas_previas_d2cb29fc"), InteriorIcon.BIBLIOTECA) {
        SettingsDescription(tr("ui_las_caratulas_descargadas_y_e7993539"))
        if (busy) androidx.compose.material3.LinearProgressIndicator(Modifier.fillMaxWidth())
        inventory?.let { data ->
            StorageLine(tr("ui_caratulas_descargadas_270db820"), tr("ui_juegos_7fc77141", data.saved.sumOf { it.titles }, storageSize(data.saved.sumOf { it.coverBytes })))
            data.saved.forEach { row ->
                val label = if (row.system == GameSystem.DS) tr("ui_ds_descargas_anteriores_a5936777") else row.system.labelEs
                StorageLine(label, tr("ui_juegos_imagenes_2dafb287", row.titles, row.coverFiles, storageSize(row.coverBytes)))
                if (row.icons > 0) SettingsDescription(tr("ui_iconos_de_no_incluidos_126a8182", row.icons, label))
            }
            StorageLine(tr("ui_cache_de_vistas_previas_1907ecff"), tr("ui_archivos_23b9fc28", data.previews.files, storageSize(data.previews.bytes)))
        }
        status?.let { SettingsDescription(it) }
        if (!busy && inventory == null) OutlinedButton(onClick = { scope.launch { update() } }) { Text(tr("ui_volver_a_consultar_cc017ca4")) }
        OutlinedButton(enabled = !busy && (inventory?.previews?.files ?: 0) > 0,
            onClick = { confirmCleanup = true }) { Text(tr("ui_limpiar_vistas_previas_23517a8c")) }
        PreferenceLink(tr("ui_abrir_caratulas_39058c61"), tr("ui_gestiona_las_imagenes_guardadas_fb0af31b"), InteriorIcon.BIBLIOTECA, onCovers)
    }
    PreferencePanel(tr("ui_carpeta_de_creamcloud_cda11a7d"), InteriorIcon.ARCHIVOS) {
        StorageLine(tr("ui_destino_de_archivos_bef5e33d"), folder ?: tr("ui_carpeta_predeterminada_803a54cb"))
        PreferenceLink(tr("ui_archivos_recibidos_6be8fcee"), tr("ui_abre_o_cambia_la_acff1746"), InteriorIcon.RECIBIDOS, onReceived)
    }
    if (confirmCleanup) AlertDialog(
        onDismissRequest = { confirmCleanup = false },
        title = { Text(tr("ui_limpiar_vistas_previas_d25ae3e0")) },
        text = { Text(tr("ui_no_se_borraran_tus_70c7c3f4")) },
        confirmButton = { TextButton(onClick = { confirmCleanup = false; scope.launch { update(clean = true) } }) { Text(tr("ui_limpiar_f3b22578")) } },
        dismissButton = { TextButton(onClick = { confirmCleanup = false }) { Text(tr("ui_cancelar_c111e0ab")) } }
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
    val section:@Composable ()->Unit={
        Column(Modifier.fillMaxWidth().padding(horizontal=5.dp,vertical=7.dp),verticalArrangement=Arrangement.spacedBy(10.dp)){
            Text(title,style=MaterialTheme.typography.titleMedium,fontWeight=FontWeight.Bold,color=MaterialTheme.colorScheme.primary)
            HorizontalDivider(color=MaterialTheme.colorScheme.outlineVariant)
            content()
        }
    }
    if(LocalUnifiedSettings.current) section() else GlassSurface(Modifier.fillMaxWidth()){section()}
}

@Composable
private fun SettingsDescription(text: String) {
    Text(text, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
}

@Composable
private fun CreamCloudAbout() {
    val uri = LocalUriHandler.current
    var section by rememberSaveable { mutableStateOf(tr("ui_acerca_de_8669f038")) }
    val sections = listOf(
        tr("ui_acerca_de_8669f038") to tr("ui_version_cream_cloud_es_d0fda5fb", CREAM_CLOUD_VERSION),
        tr("ui_agradecimientos_e3fb25a2") to tr("ui_gracias_a_la_comunidad_ad49a53f"),
        tr("ui_licencia_f0a828ae") to tr("ui_consulta_los_avisos_de_c6535879"),
        tr("ui_terminos_de_uso_e1150b9e") to tr("ui_haz_copias_de_seguridad_074addc7")
    )
    PreferencePanel(tr("ui_sobre_cream_cloud_d3fb9628"), InteriorIcon.INFO) {
        sections.forEach { (title, body) ->
            PreferenceLink(title, "", InteriorIcon.INFO) { section = if (section == title) "" else title }
            if (section == title) Column(Modifier.padding(horizontal = 7.dp, vertical = 7.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)) {
                SettingsDescription(body)
                if (title == tr("ui_agradecimientos_e3fb25a2")) CreamThirdPartyCredits()
                if (title == tr("ui_acerca_de_8669f038")) Row(horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically) {
                    Image(painterResource(Res.drawable.cc_project_qr), tr("ui_codigo_qr_del_repositorio_22a16da6"),
                        Modifier.size(76.dp))
                    OutlinedButton(onClick = {
                        runCatching { uri.openUri("https://github.com/CubyCuboy/Cream-Cloud") }
                    }) { Text(tr("ui_proyecto_en_github_f3c26586")) }
                }
            }
        }
    }
}

@Composable
private fun CreamThirdPartyCredits() {
    val uri = LocalUriHandler.current
    var openGroup by rememberSaveable { mutableStateOf("music") }
    creamCredits.groupBy { it.group }.forEach { (group, entries) ->
        PreferenceLink(tr("credit_group_" + group), entries.size.toString(), InteriorIcon.INFO) {
            openGroup = if (openGroup == group) "" else group
        }
        if (openGroup == group) entries.forEach { entry ->
            Column(Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 4.dp),
                verticalArrangement = Arrangement.spacedBy(3.dp)) {
                Text(entry.work, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
                Text(entry.creator, style = MaterialTheme.typography.bodyMedium)
                Text(entry.license, style = MaterialTheme.typography.bodySmall)
                if (entry.work == "Lobby Time") SettingsDescription(tr("credit_lobby_changes"))
                OutlinedButton(onClick = { runCatching { uri.openUri(entry.url) } }) {
                    Text(tr("credit_source"))
                }
            }
            HorizontalDivider()
        }
    }
}

@Composable
private fun WorkspaceNotchSettings(wide: Boolean) {
    val prefs by notchPreferences.collectAsState(NotchPreferences())
    val scope = rememberCoroutineScope()
    val behavior: @Composable () -> Unit = {
        PreferencePanel(tr("ui_comportamiento_c607194d"), InteriorIcon.EXPANDIR) {
            PreferenceSwitch(tr("ui_mostrar_notch_cf1f08be"), tr("ui_al_apagarlo_queda_solo_f46467fa"), prefs.visible) { scope.launch { setNotchVisible(it) } }
            PreferenceSwitch(tr("ui_permitir_expansion_7fc51fe3"), tr("ui_si_lo_desactivas_el_3978a870"),
                prefs.visible && prefs.expandable, prefs.visible) { scope.launch { setNotchExpansion(it) } }
            PreferenceSwitch(tr("ui_brillo_de_la_campana_2f834ab6"), tr("ui_no_afecta_al_contador_add868fe"),
                prefs.visible && prefs.bellGlow, prefs.visible) { scope.launch { setNotchBellGlow(it) } }
            SettingsDescription(tr("ui_ocultar_un_indicador_no_95269e89"))
        }
    }
    val content: @Composable () -> Unit = {
        PreferencePanel(tr("ui_que_se_muestra_ae913fd8"), InteriorIcon.AVISOS) {
            PreferenceSwitch(tr("ui_equipos_por_nombre_a43cbffe"), tr("ui_muestra_los_nombres_en_73d780dc"),
                prefs.visible && prefs.individualDevices, prefs.visible) { scope.launch { setNotchIndividualDevices(it) } }
            NotchIndicator.entries.forEach { option ->
                val detail = when (option) {
                    NotchIndicator.USB -> tr("ui_equipos_conectados_por_cable_eb456577")
                    NotchIndicator.LAN -> tr("ui_equipos_conectados_a_tu_3ca7ab46")
                    NotchIndicator.UPLOAD -> tr("ui_numero_de_subidas_activas_2de81b35")
                    NotchIndicator.DOWNLOAD -> tr("ui_numero_de_bajadas_activas_d00e7131")
                    NotchIndicator.ACTIVITY -> tr("ui_nombre_progreso_y_chincheta_488190c6")
                    NotchIndicator.NOTICES -> tr("ui_campana_y_avisos_pendientes_ede5a584")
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
