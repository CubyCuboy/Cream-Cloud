package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/** Tests the catalogs actually packaged on the Desktop runtime classpath. */
class AppCatalogPackagingTest {
    @Test fun packagedCatalogsContainTheSameKeysAndArguments() {
        val es = loadDefaultCatalog()
        val en = loadEnglishCatalog()
        assertTrue(es.size > 1400)
        assertEquals(es.keys, en.keys)
        val argument = Regex("""\{([0-9]+)}""")
        for ((key, spanish) in es) {
            val english = en.getValue(key)
            assertTrue(spanish.isNotBlank(), key)
            assertTrue(english.isNotBlank(), key)
            assertEquals(argument.findAll(spanish).map { it.value }.sorted().toList(),
                argument.findAll(english).map { it.value }.sorted().toList(), key)
        }
        assertEquals("Idioma", es["settings_language"])
        assertEquals("Language", en["settings_language"])
        assertEquals("Ajustes", es["preference_page_root_title"])
        assertEquals("Settings", en["preference_page_root_title"])
    }
}
