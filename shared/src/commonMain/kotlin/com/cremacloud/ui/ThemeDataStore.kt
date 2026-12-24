package com.cremacloud.ui

import com.cremacloud.core.tr
import com.cremacloud.core.WorkspaceCue
import com.cremacloud.core.workspaceEffectBanks

import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import com.cremacloud.WorkspaceNavigationPrefs
import com.cremacloud.core.LanguagePreference
import com.cremacloud.WorkspaceDestination
import com.cremacloud.decodeWorkspaceNavigation
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map

private val THEME_KEY = stringPreferencesKey("selected_theme")
private val APP_LANGUAGE_KEY = stringPreferencesKey("app_language")

internal suspend fun loadPersistedLanguage(): LanguagePreference =
    LanguagePreference.fromStored(themeDataStore.data.first()[APP_LANGUAGE_KEY])

internal suspend fun persistLanguage(language: LanguagePreference) {
    themeDataStore.edit { it[APP_LANGUAGE_KEY] = language.storageValue }
}
private val BUTTON_STYLE_KEY = stringPreferencesKey("button_style")
private val APPEARANCE_MODE_KEY = stringPreferencesKey("appearance_mode")
private val WALLPAPER_KEY = stringPreferencesKey("workspace_wallpaper")
private val PANEL_PATTERN_KEY = stringPreferencesKey("workspace_panel_pattern")
private val REDUCED_MOTION_KEY = booleanPreferencesKey("workspace_reduced_motion")
internal val reducedMotionPreference get()=themeDataStore.data.map { it[REDUCED_MOTION_KEY] ?: false }
internal suspend fun persistReducedMotion(value:Boolean){themeDataStore.edit { it[REDUCED_MOTION_KEY]=value }}
internal val decorationPreferences get()=themeDataStore.data.map {
    DecorationPrefs(WorkspaceWallpaper.fromStored(it[WALLPAPER_KEY]),PanelPattern.fromStored(it[PANEL_PATTERN_KEY]))
}
internal suspend fun persistDecoration(value: DecorationPrefs) {
    themeDataStore.edit {
        it[WALLPAPER_KEY]=value.wallpaper.stored
        it[PANEL_PATTERN_KEY]=value.panel.stored
    }
}
private val SMART_COVER_DOWNLOAD_KEY = booleanPreferencesKey("smart_cover_download")
private val PRIVATE_MODE_KEY = booleanPreferencesKey("private_mode")
private val SHOW_LAN_ADDRESSES_KEY = booleanPreferencesKey("show_lan_addresses")
internal val showLanAddressesPreference
    get() = themeDataStore.data.map { it[SHOW_LAN_ADDRESSES_KEY] ?: false }

internal suspend fun setShowLanAddresses(enabled: Boolean) {
    themeDataStore.edit { it[SHOW_LAN_ADDRESSES_KEY] = enabled }
}
internal val smartCoverDownloadPreference
    get() = themeDataStore.data.map { it[SMART_COVER_DOWNLOAD_KEY] ?: true }

internal val privateModePreference
    get() = themeDataStore.data.map { it[PRIVATE_MODE_KEY] ?: false }

internal suspend fun persistSmartCoverDownload(enabled: Boolean) {
    themeDataStore.edit { it[SMART_COVER_DOWNLOAD_KEY] = enabled }
}

internal suspend fun persistPrivateMode(enabled: Boolean) {
    themeDataStore.edit { it[PRIVATE_MODE_KEY] = enabled }
}

/**
 * Instancia de DataStore de la plataforma (Android / JVM).
 */
internal expect val themeDataStore: DataStore<Preferences>

internal suspend fun loadPersistedAppearance(): Triple<CremaAppTheme, ButtonStyle, AppearanceMode> {
    val preferences = themeDataStore.data.first()
    return Triple(CremaAppTheme.fromStored(preferences[THEME_KEY]),
        ButtonStyle.fromStored(preferences[BUTTON_STYLE_KEY]), AppearanceMode.fromStored(preferences[APPEARANCE_MODE_KEY]))
}

internal suspend fun persistAppearance(theme: CremaAppTheme, style: ButtonStyle, mode: AppearanceMode) {
    themeDataStore.edit {
        it[THEME_KEY] = theme.storageValue
        it[BUTTON_STYLE_KEY] = style.storageValue
        it[APPEARANCE_MODE_KEY] = mode.storageValue
    }
}

internal enum class NotchIndicator(private val labelKey: String) {
    USB("ui_dispositivos_usb_f26f9dd4"), LAN("ui_dispositivos_lan_bff47487"), UPLOAD("ui_contador_de_envios_d26fbe1b"),
    DOWNLOAD("ui_contador_de_descargas_4c1a1ed6"), ACTIVITY("ui_transferencia_activa_7168d70d"), NOTICES("ui_campana_de_avisos_fff2f022");

    val label: String get() = tr(labelKey)
}

internal data class NotchPreferences(
    val visible: Boolean = true,
    val expandable: Boolean = true,
    val hidden: Set<NotchIndicator> = emptySet(),
    val individualDevices: Boolean = false,
    val bellGlow: Boolean = true
) {
    fun shows(indicator: NotchIndicator): Boolean = indicator !in hidden
}
private val notchVisibleKey = booleanPreferencesKey("workspace_notch_visible")
private val notchExpandableKey = booleanPreferencesKey("workspace_notch_expandable")
private val notchHiddenKey = androidx.datastore.preferences.core.stringSetPreferencesKey("workspace_notch_hidden")
private val notchBellGlowKey = booleanPreferencesKey("workspace_notch_bell_glow")
private val notchIndividualKey = booleanPreferencesKey("workspace_notch_individual_devices")

internal val notchPreferences get() = themeDataStore.data.map {
    val input = it[notchHiddenKey].orEmpty()
    NotchPreferences(it[notchVisibleKey] ?: true, it[notchExpandableKey] ?: true,
        NotchIndicator.entries.filter { option -> option.name in input }.toSet(),
        it[notchIndividualKey] ?: false, it[notchBellGlowKey] ?: true)
}

internal suspend fun setNotchIndividualDevices(individual: Boolean) {
    themeDataStore.edit { if (it[notchVisibleKey] != false) it[notchIndividualKey] = individual }
}

internal suspend fun setNotchIndicator(indicator: NotchIndicator, visible: Boolean) {
    themeDataStore.edit {
        if (it[notchVisibleKey] != false) {
            val hidden = it[notchHiddenKey].orEmpty()
            it[notchHiddenKey] = if (visible) hidden - indicator.name else hidden + indicator.name
        }
    }
}

internal suspend fun setNotchVisible(visible: Boolean) {
    themeDataStore.edit { it[notchVisibleKey] = visible }
}

internal suspend fun setNotchExpansion(expandable: Boolean) {
    themeDataStore.edit {
        if (it[notchVisibleKey] != false) it[notchExpandableKey] = expandable
    }
}

internal suspend fun setNotchBellGlow(enabled: Boolean) {
    themeDataStore.edit { if (it[notchVisibleKey] != false) it[notchBellGlowKey] = enabled }
}

private val firstRunCompleteKey = booleanPreferencesKey("first_run_complete_v1")
private val soundEffectsEnabledKey = booleanPreferencesKey("sound_effects_enabled")
private val soundMusicEnabledKey = booleanPreferencesKey("sound_music_enabled")
private val soundEffectsVolumeKey = intPreferencesKey("sound_effects_volume")
private val soundMusicVolumeKey = intPreferencesKey("sound_music_volume")

private val firstRunStartedKey = booleanPreferencesKey("first_run_started_v1")

internal fun onboardingIsComplete(
    completed: Boolean, started: Boolean, hasLegacySetup: Boolean, needsLocalConfirmation: Boolean
): Boolean = !needsLocalConfirmation && (completed || (!started && hasLegacySetup))

internal suspend fun resolveFirstRun(hasLegacyFolder: Boolean, needsLocalConfirmation: Boolean): Boolean {
    val prefs = themeDataStore.edit { state ->
        val complete = onboardingIsComplete(
            completed = state[firstRunCompleteKey] == true,
            started = state[firstRunStartedKey] == true,
            hasLegacySetup = hasLegacyFolder || state[THEME_KEY] != null || state[BUTTON_STYLE_KEY] != null,
            needsLocalConfirmation = needsLocalConfirmation
        )
        if (complete) state[firstRunCompleteKey] = true else {
            state.remove(firstRunCompleteKey)
            state[firstRunStartedKey] = true
        }
    }
    return prefs[firstRunCompleteKey] == true
}

internal suspend fun persistFirstRun(choices: SetupChoices, automaticUpdatesKey: Preferences.Key<Boolean>? = null) {
    themeDataStore.edit {
        it[APP_LANGUAGE_KEY] = choices.language.storageValue
        it[THEME_KEY] = choices.theme.storageValue
        it[BUTTON_STYLE_KEY] = choices.style.storageValue
        it[APPEARANCE_MODE_KEY] = choices.appearanceMode.storageValue
        it[WALLPAPER_KEY]=choices.decoration.wallpaper.stored
        it[PANEL_PATTERN_KEY]=choices.decoration.panel.stored
        it[notchVisibleKey] = choices.notch
        it[notchExpandableKey] = choices.expansion
        it[notchHiddenKey] = choices.hiddenIndicators.map { option -> option.name }.toSet()
        it[notchIndividualKey] = choices.individualDevices
        it[soundEffectsEnabledKey] = choices.effects
        it[soundMusicEnabledKey] = choices.music
        it[soundEffectsVolumeKey] = choices.effectsVolume.coerceIn(0, 100)
        it[soundMusicVolumeKey] = choices.musicVolume.coerceIn(0, 100)
        it[SHOW_LAN_ADDRESSES_KEY] = choices.showLanAddresses
        automaticUpdatesKey?.let { key -> it[key] = choices.automaticUpdates }
        it.remove(wizardDraftKey)
        it[firstRunCompleteKey] = true
    }
}

internal data class WorkspaceSoundPrefs(
    val effects: Boolean = true,
    val effectsVolume: Int = 65,
    val music: Boolean = false,
    val musicVolume: Int = 35,
    val track: com.cremacloud.core.WorkspaceMusicTrack? = null,
    val library: List<com.cremacloud.core.WorkspaceMusicTrack> = emptyList(),
    val hiddenSystemTracks: Set<String> = emptySet(),
    val musicLoop: Boolean = true,
    val masterVolume: Int = 100,
    val effectBank: String = "system",
    val cueOverrides: Map<WorkspaceCue,String> = emptyMap()
)
private val soundBankKey = stringPreferencesKey("sound_effect_bank")
internal suspend fun setWorkspaceEffectBank(id: String) {
    require(id in com.cremacloud.core.workspaceEffectBanks)
    themeDataStore.edit { it[soundBankKey] = id }
}
internal const val WORKSPACE_EFFECT_MUTE = "mute"
private fun workspaceCueKey(cue:WorkspaceCue) = stringPreferencesKey("sound_cue_" + cue.name.lowercase())
internal fun readWorkspaceCueOverrides(prefs:Preferences):Map<WorkspaceCue,String> =
    WorkspaceCue.entries.mapNotNull { cue ->
        prefs[workspaceCueKey(cue)]?.takeIf { it==WORKSPACE_EFFECT_MUTE || it in workspaceEffectBanks }?.let { cue to it }
    }.toMap()

internal suspend fun setWorkspaceCueOverride(
    cue:WorkspaceCue, bank:String?, store:DataStore<Preferences> = themeDataStore
) {
    require(bank==null||bank==WORKSPACE_EFFECT_MUTE||bank in workspaceEffectBanks)
    store.edit { prefs ->
        val key=workspaceCueKey(cue)
        if(bank==null)prefs.remove(key) else prefs[key]=bank
    }
}

private val soundMasterKey = intPreferencesKey("sound_master_volume")
private val musicHiddenKey = androidx.datastore.preferences.core.stringSetPreferencesKey("workspace_music_hidden_system")
private val musicLoopKey = booleanPreferencesKey("workspace_music_loop")
internal suspend fun setWorkspaceMusicLoop(on: Boolean) { themeDataStore.edit { it[musicLoopKey] = on } }
internal suspend fun restoreWorkspaceSystemMusic() { themeDataStore.edit { it.remove(musicHiddenKey) } }
private val musicLocationKey = stringPreferencesKey("workspace_music_location")
private val musicNameKey = stringPreferencesKey("workspace_music_name")
private val musicLibraryKey = androidx.datastore.preferences.core.stringSetPreferencesKey("workspace_music_library")
internal fun encodeWorkspaceTrack(track: com.cremacloud.core.WorkspaceMusicTrack): String =
    track.name.length.toString() + ":" + track.name + track.location
internal fun decodeWorkspaceTrack(value: String): com.cremacloud.core.WorkspaceMusicTrack? {
    val separator = value.indexOf(':')
    if (separator <= 0) return null
    val length = value.substring(0, separator).toIntOrNull() ?: return null
    val start = separator + 1
    if (length <= 0 || length >= value.length - start) return null
    return com.cremacloud.core.WorkspaceMusicTrack(value.substring(start + length), value.substring(start, start + length))
}
internal val workspaceSoundPreferences get() = themeDataStore.data.map {
    WorkspaceSoundPrefs(
        it[soundEffectsEnabledKey] ?: true, it[soundEffectsVolumeKey] ?: 65,
        it[soundMusicEnabledKey] ?: false, it[soundMusicVolumeKey] ?: 35,
        it[musicLocationKey]?.let { uri -> com.cremacloud.core.WorkspaceMusicTrack(uri, it[musicNameKey] ?: tr("ui_pista_elegida_a2983aa2")) },
        it[musicLibraryKey].orEmpty().mapNotNull(::decodeWorkspaceTrack).sortedBy { track -> track.name.lowercase() },
        hiddenSystemTracks = it[musicHiddenKey].orEmpty(), musicLoop = it[musicLoopKey] ?: true,
        masterVolume = it[soundMasterKey] ?: 100,
        effectBank = it[soundBankKey]?.takeIf { id -> id in workspaceEffectBanks } ?: "system",
        cueOverrides = readWorkspaceCueOverrides(it)
    )
}
internal suspend fun setWorkspaceMasterVolume(level: Int) {
    themeDataStore.edit { it[soundMasterKey] = level.coerceIn(0, 100) }
}

internal suspend fun setWorkspaceSoundEnabled(music: Boolean, enabled: Boolean) {
    themeDataStore.edit { it[if (music) soundMusicEnabledKey else soundEffectsEnabledKey] = enabled }
}
internal suspend fun setWorkspaceSoundVolume(music: Boolean, level: Int) {
    themeDataStore.edit { it[if (music) soundMusicVolumeKey else soundEffectsVolumeKey] = level.coerceIn(0, 100) }
}
internal suspend fun setWorkspaceMusicTrack(track: com.cremacloud.core.WorkspaceMusicTrack) {
    themeDataStore.edit {
        it[musicLocationKey] = track.location
        it[musicNameKey] = track.name
        if (com.cremacloud.core.isBundledWorkspaceTrack(track)) {
            it[musicHiddenKey] = it[musicHiddenKey].orEmpty() - track.location
            return@edit
        }
        it[musicLibraryKey] = it[musicLibraryKey].orEmpty().filterNot { stored ->
            decodeWorkspaceTrack(stored)?.location == track.location
        }.toSet() + encodeWorkspaceTrack(track)
    }
}
internal suspend fun removeWorkspaceMusicTrack(track: com.cremacloud.core.WorkspaceMusicTrack) {
    themeDataStore.edit {
        if (com.cremacloud.core.isBundledWorkspaceTrack(track)) it[musicHiddenKey] = it[musicHiddenKey].orEmpty() + track.location
        it[musicLibraryKey] = it[musicLibraryKey].orEmpty().filterNot { stored ->
            decodeWorkspaceTrack(stored)?.location == track.location
        }.toSet()
        if (it[musicLocationKey] == track.location) { it.remove(musicLocationKey); it.remove(musicNameKey) }
    }
}

private val navShownKey = booleanPreferencesKey("workspace_navigation_shown")
private val navMobileOrderKey = stringPreferencesKey("workspace_navigation_mobile")
private val navDesktopOrderKey = stringPreferencesKey("workspace_navigation_desktop")
private fun navOrderKey(mobile: Boolean) = if (mobile) navMobileOrderKey else navDesktopOrderKey

internal fun workspaceNavPreferences(mobile: Boolean) = themeDataStore.data.map {
    WorkspaceNavigationPrefs(it[navShownKey] ?: true, decodeWorkspaceNavigation(it[navOrderKey(mobile)], mobile))
}

internal suspend fun setWorkspaceNavVisible(visible: Boolean) {
    themeDataStore.edit { it[navShownKey] = visible }
}

internal suspend fun editWorkspaceNav(mobile: Boolean, edit: (List<WorkspaceDestination>) -> List<WorkspaceDestination>) {
    themeDataStore.edit { current ->
        val key = navOrderKey(mobile)
        current[key] = edit(decodeWorkspaceNavigation(current[key], mobile)).distinct().joinToString(",") { it.name }
    }
}

internal suspend fun resetWorkspaceNav(mobile: Boolean) {
    themeDataStore.edit {
        it.remove(navOrderKey(mobile))
        it[navShownKey] = true
    }
}
