package com.cremacloud.ui

import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map

private val THEME_KEY = stringPreferencesKey("selected_theme")
private val BUTTON_STYLE_KEY = stringPreferencesKey("button_style")
private val SMART_COVER_DOWNLOAD_KEY = booleanPreferencesKey("smart_cover_download")

internal val smartCoverDownloadPreference
    get() = themeDataStore.data.map { it[SMART_COVER_DOWNLOAD_KEY] ?: true }

internal suspend fun persistSmartCoverDownload(enabled: Boolean) {
    themeDataStore.edit { it[SMART_COVER_DOWNLOAD_KEY] = enabled }
}

/**
 * Instancia de DataStore de la plataforma (Android / JVM).
 */
internal expect val themeDataStore: DataStore<Preferences>

internal suspend fun loadPersistedAppearance(): Pair<CremaAppTheme, ButtonStyle> {
    val preferences = themeDataStore.data.first()
    return CremaAppTheme.fromStored(preferences[THEME_KEY]) to ButtonStyle.fromStored(preferences[BUTTON_STYLE_KEY])
}

internal suspend fun persistTheme(value: String) {
    themeDataStore.edit { it[THEME_KEY] = value }
}

internal suspend fun persistButtonStyle(value: String) {
    themeDataStore.edit { it[BUTTON_STYLE_KEY] = value }
}
