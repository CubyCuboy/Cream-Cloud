package com.cremacloud.ui

import kotlin.math.abs
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class LanRingTest {
    @Test fun layoutKeepsEveryNodeOnItsOwnBranch() {
        for (count in 1..6) {
            val points = lanRingPoints(count)
            assertEquals(count, points.toSet().size)
            assertTrue(points.all { abs(it.x * it.x + it.y * it.y - 1f) < .0001f })
        }
    }

    @Test fun emptyMapHasNoBranches() = assertTrue(lanRingPoints(0).isEmpty())
}
