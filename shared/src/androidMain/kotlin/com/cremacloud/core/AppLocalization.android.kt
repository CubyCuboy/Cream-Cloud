package com.cremacloud.core

private val testDefaultCatalog by lazy {
    readDefaultCatalog { AppLanguage::class.java.getResourceAsStream("/" + DEFAULT_APP_CATALOG)?.use { it.readBytes() } }
}
private val androidDefaultCatalog by lazy {
    readDefaultCatalog {
        CremaAndroidContext.appContext()?.assets?.open(DEFAULT_APP_CATALOG)?.use { it.readBytes() }
    }.ifEmpty { testDefaultCatalog }
}

internal actual fun loadDefaultCatalog(): Map<String, String> =
    // Host tests have no application context; do not freeze the Android-assets lookup before initialization.
    if (CremaAndroidContext.appContext() == null) testDefaultCatalog else androidDefaultCatalog

private val testEnglishCatalog by lazy {
    readDefaultCatalog { AppLanguage::class.java.getResourceAsStream("/" + DEFAULT_APP_CATALOG.replace("es.json", "en.json"))?.use { it.readBytes() } }
}
private val androidEnglishCatalog by lazy {
    readDefaultCatalog {
        CremaAndroidContext.appContext()?.assets?.open(DEFAULT_APP_CATALOG.replace("es.json", "en.json"))?.use { it.readBytes() }
    }.ifEmpty { testEnglishCatalog }
}
internal actual fun loadEnglishCatalog(): Map<String, String> =
    if (CremaAndroidContext.appContext() == null) testEnglishCatalog else androidEnglishCatalog

internal actual fun systemLanguageTag(): String = runCatching {
    android.content.res.Resources.getSystem().configuration.locales[0]?.toLanguageTag()
}.getOrNull() ?: java.util.Locale.getDefault().toLanguageTag()
