package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith

class AppLocalizationTest {
    @Test fun systemIsDefaultAndExplicitPersistedChoicesRestore() {
        assertEquals(LanguagePreference.SYSTEM, LanguagePreference.fromStored(null))
        assertEquals(LanguagePreference.SYSTEM, LanguagePreference.fromStored("unsupported"))
        assertEquals(LanguagePreference.SYSTEM, LanguagePreference.fromStored("system"))
        assertEquals(LanguagePreference.EN, LanguagePreference.fromStored("EN"))
        assertEquals(LanguagePreference.ES, LanguagePreference.fromStored("es"))
        assertEquals(AppLanguage.EN, LanguagePreference.SYSTEM.resolve("en-US"))
        assertEquals(AppLanguage.EN, LanguagePreference.SYSTEM.resolve("EN_gb"))
        assertEquals(AppLanguage.ES, LanguagePreference.SYSTEM.resolve("es-CL"))
        assertEquals(AppLanguage.ES, LanguagePreference.SYSTEM.resolve("pt-BR"))
        assertEquals(AppLanguage.ES, LanguagePreference.ES.resolve("en-US"))
        assertEquals(AppLanguage.EN, LanguagePreference.EN.resolve("es-CL"))
    }

    @Test fun usesSpanishForMissingEnglishKeysAndPreservesAccents() {
        val es = parseAppCatalog("""{"title":"Configuración","only_es":"Conexión LAN"}""")
        val en = parseAppCatalog("""{"title":"Settings"}""")
        val catalogs = AppCatalogs(mapOf(AppLanguage.ES to es, AppLanguage.EN to en))
        assertEquals("Settings", catalogs.lookup(AppLanguage.EN, "title"))
        assertEquals("Configuración", catalogs.lookup(AppLanguage.ES, "title"))
        assertEquals("Conexión LAN", catalogs.lookup(AppLanguage.EN, "only_es"))
        assertEquals("missing", catalogs.lookup(AppLanguage.ES, "missing"))
        assertFailsWith<IllegalArgumentException> { parseAppCatalog("""{"not_string":15}""") }
    }

    @Test fun placeholdersAreIndexedRepeatedAndNeverReexpanded() {
        assertEquals(
            "2: {1} → 2; {8}",
            formatAppString("{1}: {0} → {1}; {8}", arrayOf<Any?>("{1}", 2))
        )
        assertEquals("Ruta: \\home\\4", formatAppString("Ruta: {0}", arrayOf("\\home\\4")))
        assertEquals("{literal} / { / } / x", formatAppString("{literal} / { / } / {0}", arrayOf("x")))
        assertEquals("{0} / literal", formatAppString("{0} / literal", emptyArray()))
    }
}
