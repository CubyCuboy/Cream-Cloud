package com.cremacloud.ui

import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.PreferenceDataStoreFactory
import java.io.File

internal actual val themeDataStore: DataStore<Preferences> by lazy {
    PreferenceDataStoreFactory.create(
        produceFile = {
            File(System.getProperty("user.home"), "CremaCloudServer/theme_prefs.preferences_pb").apply {
                parentFile?.mkdirs()
            }
        }
    )
}
