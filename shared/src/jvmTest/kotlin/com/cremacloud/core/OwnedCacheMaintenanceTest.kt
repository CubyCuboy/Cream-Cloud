package com.cremacloud.core

import java.nio.file.Files
import java.util.concurrent.TimeUnit
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class OwnedCacheMaintenanceTest {
    @Test fun onlyOldKnownRegularScratchFilesAreRemoved() {
        val dir = Files.createTempDirectory("cream-owned-cache").toFile()
        try {
            val now = System.currentTimeMillis()
            val old = now - TimeUnit.DAYS.toMillis(2)
            val scratch = dir.resolve("cover-123.tmp").apply { writeText("partial"); check(setLastModified(old)) }
            val active = dir.resolve("active-456.tmp").apply { writeText("partial"); check(setLastModified(old)) }
            val recent = dir.resolve("cover-789.tmp").apply { writeText("active") }
            val original = dir.resolve("save.zip").apply { writeText("save"); check(setLastModified(old)) }
            val partial = dir.resolve("resume-123.part").apply { writeText("transfer"); check(setLastModified(old)) }
            val unknown = dir.resolve("cover-custom.tmp").apply { writeText("other"); check(setLastModified(old)) }
            val sub = dir.resolve("cover-111.tmp").apply { mkdir(); check(setLastModified(old)) }
            assertEquals(2, OwnedCacheMaintenance.sweep(dir, now))
            assertFalse(scratch.exists()); assertFalse(active.exists())
            assertTrue(recent.exists()); assertTrue(original.exists()); assertTrue(partial.exists())
            assertTrue(unknown.exists()); assertTrue(sub.isDirectory)
            assertEquals(0, OwnedCacheMaintenance.sweep(dir, now))
        } finally {
            dir.deleteRecursively()
        }
    }
}
