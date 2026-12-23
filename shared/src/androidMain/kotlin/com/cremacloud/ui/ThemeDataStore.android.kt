package com.cremacloud.ui

import com.cremacloud.core.tr
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.PreferenceDataStoreFactory
import com.cremacloud.core.CremaAndroidContext
import java.io.File

internal actual val themeDataStore: DataStore<Preferences> by lazy {
    PreferenceDataStoreFactory.create(
        produceFile = {
            val ctx = CremaAndroidContext.appContext()
                ?: error(tr("android_context_uninitialized"))
            File(ctx.filesDir, "datastore/theme_prefs.preferences_pb").apply {
                parentFile?.mkdirs()
            }
        }
    )
}
