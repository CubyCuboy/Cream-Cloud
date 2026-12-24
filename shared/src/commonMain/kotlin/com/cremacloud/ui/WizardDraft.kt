package com.cremacloud.ui

import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringSetPreferencesKey
import kotlinx.coroutines.flow.first

internal val wizardDraftKey = stringSetPreferencesKey("setup_draft_nonpersonal_v1")
internal fun restoreSetupStep(stored: String?, folder: String?): SetupStep {
    val step = SetupStep.entries.find { it.name == stored } ?: SetupStep.LANGUAGE
    return if (step.ordinal > SetupStep.FILES.ordinal && folder.isNullOrBlank()) SetupStep.FILES else step
}
internal suspend fun loadWizardDraft(): Map<String,String> =
    themeDataStore.data.first()[wizardDraftKey].orEmpty().mapNotNull {
        if ('=' !in it) null else it.substringBefore('=') to it.substringAfter('=')
    }.toMap()
internal suspend fun saveWizardDraft(values: Map<String,String>) {
    val safe = setOf("step","language","mode","theme","style","effects","effectVol","music","musicVol",
        "notch","expand","individual","hidden","ip","auto","wallpaper","panel")
    themeDataStore.edit { it[wizardDraftKey] = values.filterKeys { k -> k in safe }
        .map { (k,v) -> "$k=$v" }.toSet() }
}
