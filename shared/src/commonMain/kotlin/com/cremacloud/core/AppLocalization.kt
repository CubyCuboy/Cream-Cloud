package com.cremacloud.core

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.cremacloud.ui.loadPersistedLanguage
import com.cremacloud.ui.persistLanguage
import cremacloud.shared.generated.resources.Res
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

enum class AppLanguage(val storageValue: String) {
    ES("es"), EN("en");

    companion object {
        internal fun fromStored(value: String?): AppLanguage =
            entries.firstOrNull { it.storageValue == value?.trim()?.lowercase() } ?: ES
    }
}

internal enum class LanguagePreference(val storageValue: String, private val labelKey: String) {
    SYSTEM("system", "language_system"), ES("es", "language_spanish"), EN("en", "language_english");

    val displayName: String get() = tr(labelKey)

    fun resolve(systemTag: String): AppLanguage = when (this) {
        ES -> AppLanguage.ES
        EN -> AppLanguage.EN
        SYSTEM -> if (systemTag.trim().substringBefore('-').substringBefore('_').equals("en", true))
            AppLanguage.EN else AppLanguage.ES
    }

    companion object {
        fun fromStored(value: String?): LanguagePreference =
            entries.firstOrNull { it.storageValue == value?.trim()?.lowercase() } ?: SYSTEM
    }
}

internal expect fun systemLanguageTag(): String

private val indexedArgument = Regex("""\{([0-9]+)\}""")

internal fun formatAppString(template: String, args: Array<out Any?>): String =
    if (args.isEmpty()) template
    else indexedArgument.replace(template) { token ->
        val index = token.groupValues[1].toIntOrNull()
        if (index != null && index in args.indices) args[index].toString() else token.value
    }

internal fun parseAppCatalog(json: String): Map<String, String> =
    JsonCodec.parseObject(json.removePrefix("\uFEFF")).entries.mapValues { (key, value) ->
        require(key.isNotBlank() && value is JsonValue.Str) { "Expected a string for each app translation" }
        value.value
    }

internal data class AppCatalogs(val values: Map<AppLanguage, Map<String, String>>) {
    fun lookup(language: AppLanguage, key: String): String =
        values[language]?.get(key) ?: values[AppLanguage.ES]?.get(key) ?: key
}

internal enum class LocalizationStartup { LOADING, READY, FAILED }

internal const val DEFAULT_APP_CATALOG = "composeResources/cremacloud.shared.generated.resources/files/strings/es.json"
internal expect fun loadDefaultCatalog(): Map<String, String>
internal expect fun loadEnglishCatalog(): Map<String, String>

internal fun readDefaultCatalog(read: () -> ByteArray?): Map<String, String> =
    try { read()?.decodeToString()?.let(::parseAppCatalog).orEmpty() }
    catch (_: Exception) { emptyMap() }

internal object AppLocalization {
    private data class State(
        val startup: LocalizationStartup = LocalizationStartup.LOADING,
        val preference: LanguagePreference = LanguagePreference.SYSTEM,
        val catalog: AppCatalogs = AppCatalogs(emptyMap())
    )

    private var state by mutableStateOf(State())
    private var previewPreference by mutableStateOf<LanguagePreference?>(null)
    private var deviceLanguageTag by mutableStateOf("es")
    private val startupLock = Mutex()
    private val changesLock = Mutex()

    val startup: LocalizationStartup get() = state.startup
    val preference: LanguagePreference get() = state.preference
    val language: AppLanguage get() = effective(state, previewPreference ?: state.preference)

    fun refreshSystemLanguage() {
        deviceLanguageTag = systemLanguageTag()
    }

    fun preview(preference: LanguagePreference?) {
        previewPreference = preference
    }

    fun applyPersistedPreference(preference: LanguagePreference) {
        state = state.copy(preference = preference)
    }

    private fun effective(current: State, choice: LanguagePreference): AppLanguage =
        choice.resolve(deviceLanguageTag).takeIf(current.catalog.values::containsKey)
            ?: AppLanguage.ES.takeIf(current.catalog.values::containsKey)
            ?: current.catalog.values.keys.firstOrNull() ?: choice.resolve(deviceLanguageTag)

    fun supports(choice: LanguagePreference): Boolean =
        choice == LanguagePreference.SYSTEM || choice.resolve(deviceLanguageTag) in state.catalog.values

    internal fun translate(key: String, args: Array<out Any?>): String {
        val current = state
        val template = current.catalog.values[effective(current, previewPreference ?: current.preference)]?.get(key)
            ?: (current.catalog.values[AppLanguage.ES] ?: loadDefaultCatalog())[key] ?: key
        return formatAppString(template, args)
    }

    suspend fun initialize() = startupLock.withLock {
        refreshSystemLanguage()
        if (startup != LocalizationStartup.LOADING) return@withLock
        val preferred = localizedOrNull { loadPersistedLanguage() } ?: LanguagePreference.SYSTEM
        val catalog = withContext(Dispatchers.IO) {
            AppLanguage.entries.mapNotNull { candidate ->
                val strings = localizedOrNull {
                    parseAppCatalog(Res.readBytes("files/strings/" + candidate.storageValue + ".json").decodeToString())
                }.orEmpty().ifEmpty {
                    if (candidate == AppLanguage.ES) loadDefaultCatalog() else loadEnglishCatalog()
                }
                strings.takeIf { it.isNotEmpty() }?.let { candidate to it }
            }.toMap()
        }
        state = if (catalog.isEmpty()) State(startup = LocalizationStartup.FAILED)
        else State(LocalizationStartup.READY, preferred, AppCatalogs(catalog))
    }

    suspend fun choose(preference: LanguagePreference): Boolean = withContext(NonCancellable) {
        changesLock.withLock {
            refreshSystemLanguage()
            if (!supports(preference)) return@withLock false
            val before = state
            if (before.preference == preference) return@withLock true
            // Update current Compose readers in place. A short write survives leaving Settings.
            state = before.copy(preference = preference)
            val saved = localizedOrNull { persistLanguage(preference); true } ?: false
            if (!saved) state = before
            saved
        }
    }
}

private suspend fun <T> localizedOrNull(operation: suspend () -> T): T? =
    try {
        operation()
    } catch (cancelled: CancellationException) {
        throw cancelled
    } catch (_: Exception) {
        null
    }

/** Reads the selected catalog as Compose snapshot state, without requiring a composable caller. */
fun tr(key: String, vararg args: Any?): String = AppLocalization.translate(key, args)
