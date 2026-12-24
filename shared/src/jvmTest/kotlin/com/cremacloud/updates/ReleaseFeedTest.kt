package com.cremacloud.updates

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs

class ReleaseFeedTest {
    private val feed = """
        schema=1
        android.build=4
        android.version=0.8.1
        android.file=CreamCloud-Android.apk
        android.bytes=12345
        android.sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
        android.notes=Correcciones de LAN
    """.trimIndent()

    @Test fun newerOnly() {
        val available = assertIs<UpdateCheck.Available>(ReleaseFeed.parse(feed, UpdateTarget.ANDROID, 3))
        assertEquals("0.8.1", available.release.version)
        assertEquals("Correcciones de LAN", available.release.notes)
        assertEquals(UpdateCheck.Current, ReleaseFeed.parse(feed, UpdateTarget.ANDROID, 4))
        assertEquals(UpdateCheck.Current, ReleaseFeed.parse(feed, UpdateTarget.ANDROID, 8))
        assertEquals(UpdateCheck.NoChannel, ReleaseFeed.parse(feed, UpdateTarget.WINDOWS, 8000))
    }

    @Test fun sameReleaseOnBothPlatforms() {
        val paired = feed.replace("0.8.1","1.0.1") + "\n" + feed.lines().drop(1).joinToString("\n") {
            it.replace("android.", "windows.").replace("build=4","build=1000001")
                .replace("0.8.1","1.0.1").replace("Android.apk","Windows.msi")
        }
        val a = assertIs<UpdateCheck.Available>(ReleaseFeed.parse(paired, UpdateTarget.ANDROID, 3))
        val w = assertIs<UpdateCheck.Available>(ReleaseFeed.parse(paired, UpdateTarget.WINDOWS, 1000000))
        assertEquals("1.0.1", a.release.version)
        assertEquals(a.release.version, w.release.version)
        assertEquals(UpdateCheck.Current, ReleaseFeed.parse(paired, UpdateTarget.ANDROID, 4))
        assertEquals(UpdateCheck.Current, ReleaseFeed.parse(paired, UpdateTarget.WINDOWS, 1000001))
    }

    @Test fun catalogsFixesSeparatelyAndOrdersByNativeBuild() {
        val history = feed + "\nandroid.label=0.8.1 Fix 2\nandroid.history.count=2\n" +
            feed.lines().drop(1).joinToString("\n") {
                it.replace("android.", "android.history.1.").replace("build=4","build=2")
            } + "\n" + feed.lines().drop(1).joinToString("\n") {
                it.replace("android.", "android.history.2.").replace("build=4","build=3")
            } + "\nandroid.history.2.label=0.8.1 Fix 1"
        val r = assertIs<UpdateCheck.Available>(ReleaseFeed.parse(history, UpdateTarget.ANDROID, 2))
        assertEquals(listOf(2,3,4), r.catalog.map { it.build })
        assertEquals("0.8.1 Fix 2", r.release.label)
        assertEquals("0.8.1 Fix 1", r.catalog[1].label)
        val current = assertIs<UpdateCheck.CatalogCurrent>(ReleaseFeed.parse(history, UpdateTarget.ANDROID, 4))
        assertEquals(r.catalog,current.catalog)
        assertFailsWith<IllegalArgumentException> {
            ReleaseFeed.parse(history.replace("history.2.build=3", "history.2.build=2"), UpdateTarget.ANDROID, 2)
        }
    }

    @Test fun verifyBeforeSaving() {
        val bytes = "abc".encodeToByteArray()
        val entry = UpdateRelease("1.0.1", 4, "", "CreamCloud.apk", 3L,
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
        val out = ByteArrayOutputStream()
        val good = ReleaseFeed.copyChecked(ByteArrayInputStream(bytes), out, entry) {}
        assertEquals(true, good)
        assertEquals("abc", out.toString())
        for (data in listOf("ab", "abcd", "xyz")) {
            assertEquals(false, ReleaseFeed.copyChecked(ByteArrayInputStream(data.encodeToByteArray()),
                ByteArrayOutputStream(), entry) {})
        }
    }

    @Test fun neverOpenAReplacedOrOutOfDirectoryPackage() {
        val dir = java.nio.file.Files.createTempDirectory("update-verification").toFile()
        try {
            val entry = UpdateRelease("1.0.1",4,"","CreamCloud-Android.apk",3L,
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
            val apk = dir.resolve("CreamCloud-1.0.1-4.apk")
            apk.writeText("abc")
            assertEquals(true, ReleaseFeed.verifiedLocal(dir, UpdateTarget.ANDROID,entry,apk))
            val wrong = dir.resolve("other.apk").apply { writeText("abc") }
            assertEquals(false, ReleaseFeed.verifiedLocal(dir,UpdateTarget.ANDROID,entry,wrong))
            apk.writeText("xyz")
            assertEquals(false, ReleaseFeed.verifiedLocal(dir,UpdateTarget.ANDROID,entry,apk))
        } finally { dir.deleteRecursively() }
    }

    @Test fun rejectMalformedMetadata() {
        for (malformed in listOf(
            feed.replace("schema=1", "schema=9"),
            feed.replace("CreamCloud-Android.apk", "../file.apk"),
            feed.replace(".apk", ".exe"),
            feed.replace("android.bytes=12345", "android.bytes=0"),
            feed.replace(Regex("a{64}"), "abcd")
        )) assertFailsWith<IllegalArgumentException> { ReleaseFeed.parse(malformed, UpdateTarget.ANDROID, 3) }
        assertFailsWith<IllegalArgumentException> {
            ReleaseFeed.readManifest(ByteArrayInputStream(ByteArray(32769)))
        }
    }
}
