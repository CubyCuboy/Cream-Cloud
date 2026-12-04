package com.cremacloud.core

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class GameTdbArtTest {

    @Test
    fun testExtendedCatalogMatchesDownloadedProductCodes() {
        val catalog = parseCoverCatalog(
            GameSystem.WIIU,
            "\uFEFFTITLES = https://www.gametdb.com\nARDE01 = Super Mario 3D World\nARDE = Super Mario 3D World\nBAD = Ignored"
        )

        val title = catalog.single()
        assertEquals("Super Mario 3D World", title.name)
        assertTrue(GameSeedCatalog.matches(title, "WUP-P-ARDE"))
        assertEquals(
            GameSeedCatalog.coverCatalogId(GameSystem.WIIU, "WUP-P-ARDE"),
            GameSeedCatalog.coverCatalogId(title.system, title.titleId)
        )
    }

    @Test
    fun testSaveNamesResolveRecognizedGamesWithoutGuessingTheConsole() {
        val catalog = listOf(
            GameTitle("AMKE01", "Mario Kart 8", GameSystem.WIIU),
            GameTitle("ARDE01", "Super Mario 3D World", GameSystem.WIIU),
            GameTitle("AMKE", "Another Game", GameSystem.DS)
        )
        assertEquals(catalog[0], matchSaveCover("Backup WUP-P-AMKE.zip", catalog))
        assertEquals(catalog[1], matchSaveCover("Super Mario 3D World (USA).zip", catalog))
        assertEquals(catalog[1], matchSaveCover("ARDE01_backup.sav", catalog))
        assertEquals(null, matchSaveCover("AMKE01.sav", catalog))
        assertEquals(null, matchSaveCover("backup.dat", catalog))
    }

    @Test
    fun testCoverThumbnailIsReusedWithoutASecondNetworkFetch() {
        val directory = java.nio.file.Files.createTempDirectory("cover-preview-cache").toFile()
        try {
            val decode: (ByteArray) -> String? = { bytes -> bytes.decodeToString().takeIf { it == "preview" } }
            assertEquals("preview", loadCachedCoverThumbnail(directory, "wii:RMCE01", decode) {
                "preview".encodeToByteArray()
            })
            assertEquals("preview", loadCachedCoverThumbnail(directory, "wii:RMCE01", decode) {
                error("The disk cache should supply the thumbnail")
            })
            assertEquals(null, loadCachedCoverThumbnail(directory, "wii:missing", decode) {
                "invalid".encodeToByteArray()
            })
            assertEquals(1, directory.listFiles()?.size)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun testClearingPreviewCacheCountsOnlyPreviewsAndSkipsAnInFlightWrite() {
        val directory = java.nio.file.Files.createTempDirectory("cover-preview-clear").toFile()
        try {
            val saved = directory.resolve("saved.png").apply { writeText("saved cover") }
            val decode: (ByteArray) -> String? = { it.decodeToString() }
            loadCachedCoverThumbnail(directory, "first", decode) { "preview".encodeToByteArray() }
            assertEquals(7L, coverThumbnailCacheBytes(directory))

            loadCachedCoverThumbnail(directory, "in flight", decode) {
                assertEquals(0L, clearCoverThumbnailCache(directory))
                "late preview".encodeToByteArray()
            }
            assertEquals(0L, coverThumbnailCacheBytes(directory))
            assertEquals("saved cover", saved.readText())
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun testTitleIdValidation() {
        assertTrue(GameTdbArt.isValidTitleId("WUP-P-ALZE"))
        assertTrue(GameTdbArt.isValidTitleId("RVL-RMCE"))
        assertTrue(GameTdbArt.isValidTitleId("CTR-P-ASME"))
        assertTrue(GameTdbArt.isValidTitleId("A5DJ"))
        assertTrue(GameTdbArt.isValidTitleId("Super Mario 3D World"))
    }

    @Test
    fun testCandidateUrlGeneration() {
        val wiiuUrls = GameTdbArt.buildCandidateUrls(GameSystem.WIIU, "WUP-P-ALZE")
        assertTrue(wiiuUrls.isNotEmpty())
        assertTrue(wiiuUrls.any { it.contains("ALZE01") })

        val wiiUrls = GameTdbArt.buildCandidateUrls(GameSystem.WII, "RVL-RMCE")
        assertTrue(wiiUrls.isNotEmpty())
        assertTrue(wiiUrls.any { it.contains("RMCE01") })
    }


    @Test
    fun testCoverBatchResumesWithoutDownloadingSavedVariants() {
        val root = java.nio.file.Files.createTempDirectory("cover-batch").toFile()
        try {
            val title = GameTitle("RVL-RMCE", "Mario Kart Wii", GameSystem.WII)
            val console = root.resolve(title.system.key)
            val jpeg = byteArrayOf(0xff.toByte(), 0xd8.toByte(), 0xff.toByte())
            val interrupted = fetchCoverBatch(console, title, onProgress = {}) { url ->
                if ("/cover/US/" in url) GameTdbArt.Response(200, jpeg)
                else GameTdbArt.Response(-1, null)
            }
            assertEquals(1, interrupted.saved)
            assertTrue(interrupted.error != null)

            val queried = mutableListOf<String>()
            val progress = mutableListOf<CoverBatchProgress>()
            val resumed = fetchCoverBatch(console, title, onProgress = { progress.add(it) }) { url ->
                queried.add(url)
                if ("/coverfullHQ/EN/" in url) GameTdbArt.Response(200, jpeg)
                else GameTdbArt.Response(404, null)
            }
            assertEquals(CoverBatchResult(1), resumed)
            assertTrue(queried.none { "/cover/US/" in it })
            assertEquals(progress.last().total, progress.last().checked)
            assertEquals(
                listOf("cover" to "US", "coverfullHQ" to "EN"),
                mergeCoverVariants(root, emptyList()).single().variants.map { it.type to it.region }
            )
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun testPinnedVariantSurvivesReloadAndOriginalCanBeRestored() {
        val root = java.nio.file.Files.createTempDirectory("cover-pin").toFile()
        try {
            val title = GameTitle("RVL-RMCE", "Mario Kart Wii", GameSystem.WII)
            val console = root.resolve(title.system.key).apply { mkdirs() }
            val original = console.resolve("${title.titleId}.png").apply { writeText("original") }
            val cover = DownloadedCover(title.titleId, title.name, title.system, original.path, original.length().toInt())
            val jpeg = byteArrayOf(0xff.toByte(), 0xd8.toByte(), 0xff.toByte())
            fetchCoverBatch(console, title, onProgress = {}) { url ->
                if ("/cover/US/" in url || "/cover3D/US/" in url) GameTdbArt.Response(200, jpeg)
                else GameTdbArt.Response(404, null)
            }

            val variants = mergeCoverVariants(root, listOf(cover)).single().variants
            for (variant in variants) {
                assertTrue(pinCoverVariant(console, title.titleId, variant.path))
                val reloaded = mergeCoverVariants(root, listOf(cover)).single()
                assertEquals(variant.path, reloaded.path)
                assertEquals(variant.path, reloaded.pinnedVariantPath)
                assertEquals(original.path, reloaded.originalPath)
            }
            assertEquals("original", original.readText())
            assertTrue(pinCoverVariant(console, title.titleId, null))
            assertEquals(original.path, mergeCoverVariants(root, listOf(cover)).single().path)
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun testLiveFetchSample() {
        // Sample Wii test
        val wiiResp = GameTdbArt.fetchCover(GameSystem.WII, "RVL-RMCE")
        assertEquals(200, wiiResp.status, "Wii Mario Kart cover should return 200")
        assertTrue((wiiResp.bytes?.size ?: 0) > 1000)

        // Sample Wii U test
        val wiiuResp = GameTdbArt.fetchCover(GameSystem.WIIU, "WUP-P-ALZE")
        assertEquals(200, wiiuResp.status, "Wii U Super Mario 3D World cover should return 200")
        assertTrue((wiiuResp.bytes?.size ?: 0) > 1000)
    }
}
