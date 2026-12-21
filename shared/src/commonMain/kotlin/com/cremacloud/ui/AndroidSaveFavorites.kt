package com.cremacloud.ui

import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringSetPreferencesKey
import com.cremacloud.core.WiiUEmulator
import kotlinx.coroutines.flow.map

private val favoritesKey = stringSetPreferencesKey("android_favorite_saves")

internal fun androidFavoriteKey(emulator: WiiUEmulator, titleId: String): String =
    "${emulator.name}:${titleId.lowercase()}"

internal fun toggledFavorite(keys: Set<String>, key: String): Set<String> =
    if (key in keys) keys - key else keys + key

internal val androidSaveFavorites
    get() = themeDataStore.data.map { it[favoritesKey].orEmpty() }

internal suspend fun toggleAndroidSaveFavorite(key: String) {
    themeDataStore.edit { preferences ->
        preferences[favoritesKey] = toggledFavorite(preferences[favoritesKey].orEmpty(), key)
    }
}
