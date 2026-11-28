package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertTrue

class ProtocolAndJsonTest {

    @Test
    fun jsonCodecRoundTripAndEscapes() {
        val obj = jsonObjectOf(
            "app" to "Crema Cloud",
            "schema_version" to 1,
            "ok" to true,
            "tags" to listOf("lan", "line1\nline2", "\"quoted\""),
            "nested" to jsonObjectOf("port" to 8765)
        )
        val encoded = JsonCodec.stringify(obj, pretty = true)
        val decoded = JsonCodec.parseObject(encoded)

        assertEquals("Crema Cloud", decoded.string("app"))
        assertEquals(1, decoded.int("schema_version"))
        assertTrue(decoded.bool("ok"))
        assertEquals(8765, decoded.objOrNull("nested")?.int("port"))
        val tags = decoded.arrayOrNull("tags")?.items?.map { (it as JsonValue.Str).value }
        assertEquals(listOf("lan", "line1\nline2", "\"quoted\""), tags)
    }

    @Test
    fun titleIdSlotAndPathsValidation() {
        val (zipPath, metaPath) = CremaProtocol.cloudSlotPaths("00050000101c9400", 2)
        assertEquals("WiiUCloudSync/v1/00050000101C9400/slot_2/save.zip", zipPath)
        assertEquals("WiiUCloudSync/v1/00050000101C9400/slot_2/metadata.json", metaPath)

        assertFailsWith<IllegalArgumentException> {
            CremaProtocol.cloudSlotPaths("INVALID", 1)
        }
        assertFailsWith<IllegalArgumentException> {
            CremaProtocol.cloudSlotPaths("00050000101C9400", 4)
        }
    }

    @Test
    fun syncConflictMatrixMatchesReference() {
        assertEquals(SyncDecision.UP_TO_DATE, decideSyncAction("a", "a", "a"))
        assertEquals(SyncDecision.CLEAN_UPLOAD, decideSyncAction("b", "a", "a"))
        assertEquals(SyncDecision.CLEAN_DOWNLOAD, decideSyncAction("a", "b", "a"))
        assertEquals(SyncDecision.CONFLICT, decideSyncAction("b", "c", "a"))
        assertEquals(SyncDecision.CONFLICT, decideSyncAction("a", "b", null))
        assertEquals(SyncDecision.CLEAN_UPLOAD, decideSyncAction("a", null, null))
        assertEquals(SyncDecision.CLEAN_DOWNLOAD, decideSyncAction(null, "b", null))
    }
}
