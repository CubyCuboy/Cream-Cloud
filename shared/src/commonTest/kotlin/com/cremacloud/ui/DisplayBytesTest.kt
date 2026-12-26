package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals

class DisplayBytesTest {
    @Test fun usesDecimalUnitsAndDoesNotOverflow() {
        assertEquals("999 B",formatByteSize(999))
        assertEquals("1.0 KB",formatByteSize(1000))
        assertEquals("1.2 MB",formatByteSize(1_250_000))
        assertEquals("2.1 GB",formatByteSize(Int.MAX_VALUE))
        assertEquals("9.2 EB",formatByteSize(Long.MAX_VALUE))
    }
}
