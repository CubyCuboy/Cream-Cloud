package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals

class UsbBridgeParserTest {

    @Test
    fun parsesAdbDevicesOutput() {
        val bridge = DesktopAdbUsbBridge()
        val raw = """
            List of devices attached
            R58M12345AB            device product:beyond1lte model:SM_G973F device:beyond1 transport_id:2
            emulator-5554          unauthorized transport_id:3
        """.trimIndent()

        val devices = bridge.parseAdbDevices(raw)
        assertEquals(2, devices.size)
        assertEquals("R58M12345AB", devices[0].serial)
        assertEquals("device", devices[0].state)
        assertEquals("SM_G973F", devices[0].description)
        assertEquals("emulator-5554", devices[1].serial)
        assertEquals("unauthorized", devices[1].state)
    }
}
