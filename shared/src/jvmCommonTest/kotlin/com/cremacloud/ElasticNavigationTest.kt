package com.cremacloud

import androidx.compose.ui.geometry.Rect
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class ElasticNavigationTest {
    @Test fun horizontalTravelStretchesThenCompressesBeforeItSettles() {
        val from = Rect(0f, 0f, 64f, 48f)
        val to = Rect(138f, 0f, 202f, 48f)
        assertEquals(from, elasticNavFrame(from, to, 0f, vertical = false))
        val travel = elasticNavFrame(from, to, .40f, vertical = false)
        assertTrue(travel.width > from.width)
        assertEquals(48f, travel.height)
        val arriving = elasticNavFrame(from, to, .85f, vertical = false)
        assertTrue(arriving.width < to.width)
        assertEquals(to.center, arriving.center)
        assertEquals(to, elasticNavFrame(from, to, 1f, vertical = false))
    }

    @Test fun upwardTravelAlsoLeadsAndNeverLeavesTheAvailableAxis() {
        val from = Rect(4f, 138f, 184f, 182f)
        val to = Rect(4f, 0f, 184f, 44f)
        val frame = elasticNavFrame(from, to, .40f, vertical = true)
        assertTrue(frame.height > from.height)
        assertEquals(from.width, frame.width)
        for (i in 0..100) {
            val next = elasticNavFrame(from, to, i / 100f, vertical = true)
            assertTrue(next.top >= to.top && next.bottom <= from.bottom && next.height > 0f)
        }
        assertEquals(to, elasticNavFrame(from, to, 1f, vertical = true))
    }
}
