package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class DebugReportTest {
    private val report = "CreamCloud-Debug/1\nsession_utc=1700000000\nrecords=2\n2023-11-14T22:13:20Z [EVENT] event=1 result=0 tick=92\n".encodeToByteArray()
    private val filename="CCDebug-2023-11-14-221320-1.txt"
    @Test fun passiveReportUsesSessionDateNotArrivalDate(){
        assertEquals("2023-11-14",debugReportDay(filename,report))
        assertNull(debugReportDay("../$filename",report))
        assertNull(debugReportDay(filename.replace("14-","15-"),report))
        assertNull(debugReportDay(filename,ByteArray(70000)))
        assertNull(debugReportDay(filename,"not a diagnostic".encodeToByteArray()))
    }
}

