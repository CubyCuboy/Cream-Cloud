package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class TransferMeterTest {
    @Test
    fun reportsMeasuredSpeedAndProgressWithoutFillingMissingData() {
        var elapsed = 10L
        val meter = TransferMeter { elapsed }
        val first = meter.sample(100, null)!!
        assertNull(first.fraction)
        assertNull(first.bytesPerSecond)
        elapsed = 50
        assertNull(meter.sample(150, 500))
        elapsed = 250
        val sample = meter.sample(250, 500)!!
        assertEquals(.5f, sample.fraction)
        assertEquals(1_000L, sample.bytesPerSecond)
        assertNull(meter.sample(90, 500, force = true))
        assertEquals(1f, meter.sample(500, 500, force = true)?.fraction)
    }

    @Test
    fun inconsistentLengthDoesNotInventAPercentage() {
        val meter = TransferMeter { 0 }
        assertNull(meter.sample(501, 500)?.fraction)
    }
}
