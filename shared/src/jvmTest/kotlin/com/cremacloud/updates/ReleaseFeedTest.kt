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
        assertEquals(UpdateCheck.NoChannel, ReleaseFeed.parse("schema=1", UpdateTarget.ANDROID, 3))
    }

    @Test fun selectsOnlyAndroidBetasWithManifest() {
        val list = """
            [
              {"tag_name":"wiiu-v99.1.1-beta.1","draft":false,"prerelease":true,"assets":[{"name":"creamcloud-updates.properties"}]},
              {"tag_name":"android-v1.0.1-beta.2","draft":false,"prerelease":true,"assets":[{"name":"creamcloud-updates.properties"}]},
              {"tag_name":"android-v1.0.1-beta.10","draft":false,"prerelease":true,"assets":[{"name":"creamcloud-updates.properties"}]},
              {"tag_name":"android-v3.0.1-beta.1","draft":false,"prerelease":true,"assets":[]},
              {"tag_name":"android-v4.0.1-beta.1","draft":true,"prerelease":true,"assets":[{"name":"creamcloud-updates.properties"}]}
            ]
        """.trimIndent()
        assertEquals("android-v1.0.1-beta.10", ReleaseFeed.newestAndroidTag(list))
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
