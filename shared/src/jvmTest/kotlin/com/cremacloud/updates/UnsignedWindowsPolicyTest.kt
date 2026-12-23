package com.cremacloud.updates

import kotlin.test.Test
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class UnsignedWindowsPolicyTest {
    @Test fun onlyAnExplicitVerifiedUnsignedBetaCanBeHandedOff() {
        assertTrue(mayOpenUnsignedWindowsBeta(true,"NotSigned","NotSigned",true,true,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(false,"NotSigned","NotSigned",true,true,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"NotSigned","HashMismatch",true,true,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"Valid","NotSigned",true,true,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"NotSigned","UnknownError",true,true,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"NotSigned","NotSigned",false,true,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"NotSigned","NotSigned",true,false,true,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"NotSigned","NotSigned",true,true,false,true))
        assertFalse(mayOpenUnsignedWindowsBeta(true,"NotSigned","NotSigned",true,true,true,false))
    }
}
