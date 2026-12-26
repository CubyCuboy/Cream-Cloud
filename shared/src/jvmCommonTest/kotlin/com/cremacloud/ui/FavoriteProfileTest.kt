package com.cremacloud.ui
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class FavoriteProfileTest {
    @Test fun favoriteMatchesOnlyOriginProfileAndName() {
        val records=setOf(checkNotNull(favoriteProfileEntry("console A","80000001","Cuby")))
        assertEquals("80000001", matchingFavorite(records,"console A",listOf("80000001" to "Cuby")))
        assertNull(matchingFavorite(records,"console B",listOf("80000001" to "Cuby")))
        assertNull(matchingFavorite(records,"console A",listOf("80000001" to "Other account")))
        assertNull(favoriteProfileEntry("console A","common","Shared"))
    }
}
