package com.cremacloud.core

private val desktopDefaultCatalog by lazy {
    readDefaultCatalog { AppLanguage::class.java.getResourceAsStream("/" + DEFAULT_APP_CATALOG)?.use { it.readBytes() } }
}

internal actual fun loadDefaultCatalog(): Map<String, String> = desktopDefaultCatalog

private val desktopEnglishCatalog by lazy {
    readDefaultCatalog { AppLanguage::class.java.getResourceAsStream("/" + DEFAULT_APP_CATALOG.replace("es.json", "en.json"))?.use { it.readBytes() } }
}
internal actual fun loadEnglishCatalog(): Map<String, String> = desktopEnglishCatalog

internal actual fun systemLanguageTag(): String = java.util.Locale.getDefault(java.util.Locale.Category.DISPLAY).toLanguageTag()
