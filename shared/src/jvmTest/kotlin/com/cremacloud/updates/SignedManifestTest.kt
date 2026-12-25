package com.cremacloud.updates

import com.cremacloud.core.JsonCodec
import com.cremacloud.core.jsonObjectOf
import java.io.ByteArrayInputStream
import java.io.File
import java.nio.file.Files
import java.security.KeyPair
import java.security.KeyPairGenerator
import java.security.Signature
import java.util.Base64
import kotlin.test.*

class SignedManifestTest {
    companion object {
        // Isolated, randomly generated TEST-only key. No production private key
        // is read, saved, or embedded in the application or test fixtures.
        private val pair: KeyPair by lazy {
            KeyPairGenerator.getInstance("RSA").apply { initialize(3072) }.generateKeyPair()
        }
        private val keyId by lazy { sha256Hex(pair.public.encoded) }
        private val verifier by lazy { SignedManifestVerifier(pair.public.encoded, keyId) }
        private val encoder = Base64.getEncoder()
    }

    private fun entry(build: Int, version: String, windows: Boolean = false,
        tag: String = "android-windows-v" + version): String =
        JsonCodec.stringify(jsonObjectOf(
            "version" to version, "build" to build, "label" to version,
            "notes" to "Corrección de conexión.\nCambio de idioma.",
            "file" to if (windows) "CreamCloud-Windows.msi" else "CreamCloud-Android.apk",
            "bytes" to 123L, "sha256" to "a".repeat(64), "tag" to tag
        ))

    private fun payload(sequence: Int = 1, androidEntries: String =
        entry(10,"1.0.7",tag=PREVIEW_RELEASE_TAG)+","+entry(11,"1.0.8"),
        windowsEntries: String = entry(1_000_007,"1.0.7",true)+","+entry(1_000_008,"1.0.8",true)): String =
        """{"schema":1,"sequence":$sequence,"publishedAt":1798156800,"channels":{"wiiu":[{"tag_name":"wiiu-v0.10.0","assets":[]}],"android":[$androidEntries],"windows":[$windowsEntries]}}"""

    private fun signed(bytes: ByteArray): ByteArray {
        val signature = Signature.getInstance("SHA256withRSA").apply {
            initSign(pair.private); update(bytes)
        }.sign()
        return JsonCodec.stringify(jsonObjectOf("schema" to 1, "alg" to "RS256", "keyId" to keyId,
            "payload" to encoder.encodeToString(bytes), "signature" to encoder.encodeToString(signature))).toByteArray()
    }

    private fun signed(text: String): ByteArray = signed(text.toByteArray(Charsets.UTF_8))
    private fun replacedEnvelope(envelope: ByteArray, from: String, to: String) =
        envelope.toString(Charsets.UTF_8).replace(from,to).toByteArray()

    @Test fun signatureAuthenticatesRawBytesAndBothCompleteCatalogs() {
        val raw = " \n" + payload() + "\n "
        val manifest = verifier.verify(signed(raw))
        assertEquals(sha256Hex(raw.toByteArray()), manifest.fingerprint)
        assertEquals(1, manifest.sequence)
        val a = assertIs<UpdateCheck.Available>(manifest.check(UpdateTarget.ANDROID, 10))
        assertEquals(11,a.release.build)
        assertEquals(listOf(10,11),a.catalog.map { it.build })
        assertEquals(PREVIEW_RELEASE_TAG,a.catalog.first().tag)
        val w = assertIs<UpdateCheck.CatalogCurrent>(manifest.check(UpdateTarget.WINDOWS, 1_000_008))
        assertEquals(listOf(1_000_007,1_000_008),w.catalog.map { it.build })
        assertEquals("$RELEASES_PAGE/download/android-windows-v1.0.8/CreamCloud-Windows.msi",
            ReleaseFeed.packageUrl(UpdateTarget.WINDOWS,w.catalog.last()))
        assertEquals("$RELEASES_PAGE/download/creamcloud-preview/CreamCloud-Android.apk",
            ReleaseFeed.packageUrl(UpdateTarget.ANDROID,a.catalog.first()))
        assertEquals(UpdateCheck.NoChannel,verifier.verify(signed(payload(androidEntries=""))).check(UpdateTarget.ANDROID,1))
        assertFailsWith<IllegalArgumentException> {
            ReleaseFeed.packageUrl(UpdateTarget.ANDROID,a.release.copy(tag="../../other"))
        }
    }

    @Test fun rejectTamperingWrongAlgorithmKeyAndNoncanonicalBase64() {
        val envelope = signed(payload())
        val outer = JsonCodec.parseObject(envelope.toString(Charsets.UTF_8))
        val alteredPayload = encoder.encodeToString(payload(2).toByteArray())
        val changed = replacedEnvelope(envelope, outer.string("payload"), alteredPayload)
        val signature = outer.string("signature")
        val mutatedSignature = (if(signature[0]=='A') 'B' else 'A') + signature.drop(1)
        for (bad in listOf(changed,
            replacedEnvelope(envelope, signature, mutatedSignature),
            replacedEnvelope(envelope, "RS256", "none"),
            replacedEnvelope(envelope, keyId, "0".repeat(64)),
            replacedEnvelope(envelope, signature, signature.dropLast(1)),
            replacedEnvelope(envelope, "\"schema\":1", "\"schema\":1,\"schema\":1"),
            replacedEnvelope(envelope, "\"schema\":1", "\"schema\":1,\"extra\":0")
        )) assertFails { verifier.verify(bad) }
        // Incorrect public key id cannot initialize a verifier, irrespective of signature.
        assertFailsWith<IllegalArgumentException> { SignedManifestVerifier(pair.public.encoded, "0".repeat(64)) }
        assertFailsWith<IllegalArgumentException> {
            readSignedEnvelope(ByteArrayInputStream(ByteArray(SIGNED_FEED_MAX_BYTES + 1)))
        }
    }

    @Test fun rejectEvenSignedMalformedPayloadsAsAWhole() {
        val good = payload()
        for (bad in listOf(
            good.replace("\"schema\":1", "\"schema\":1,\"schema\":1"),
            good.replace("\"schema\":1", "\"schema\":1.0"),
            good.replace("\"sequence\":1", "\"sequence\":0"),
            good.replace("\"sequence\":1", "\"sequence\":2147483648"),
            good.replace("\"sequence\":1", "\"sequence\":1e0"),
            good.replace("\"sequence\":1", "\"extra\":0,\"sequence\":1"),
            good.replace("\"publishedAt\":1798156800","\"publishedAt\":-1"),
            good.replace("\"build\":10","\"build\":11"),
            good.replace("\"build\":10","\"build\":10.0"),
            good.replace("\"build\":10","\"build\":01"),
            good.replace("CreamCloud-Android.apk", "../other.apk"),
            good.replace("CreamCloud-Android.apk", "other.msi"),
            good.replace("android-windows-v1.0.8","https://redirect.example/"),
            good.replace("android-windows-v1.0.8","wiiu-v1.0.8"),
            good.replace("a".repeat(64),"a"),
            good.replace("\"bytes\":123","\"bytes\":1073741825"),
            good.replace("\"notes\":", "\"unused\":0,\"notes\":"),
            good.replace("Cambio de idioma.","bad\u0001raw"),
            good.replace("Cambio de idioma.","\\ud800"),
            good.replace("\"wiiu\":[","\"native\":["),
            good.replace("\"tag_name\":\"wiiu-v0.10.0\"","\"extra\":"+"[".repeat(40)+"0"+"]".repeat(40)),
            payload(androidEntries=(1..22).joinToString(",") { entry(it,"1.0.8") }),
            payload(windowsEntries=entry(2_000_001,"1.0.8",true))
        )) assertFails { verifier.verify(signed(bad)) }
        assertFails { verifier.verify(signed(byteArrayOf(0xC3.toByte(),0x28))) }
    }

    @Test fun verifiedEtagAndPersistentAntiRollbackAcrossRestart() {
        val root=Files.createTempDirectory("signed-feed-test").toFile()
        try {
            var response = SignedFeedResponse(200,"\"abc\"",envelope=signed(payload(8)))
            var conditions=mutableListOf<String?>()
            var time=1_700_000_000_000L
            fun client() = SignedFeedSession(verifier,root,{ etag ->
                conditions.add(etag);response
            },{ time })
            var session=client()
            val chosen=assertIs<UpdateCheck.Available>(session.check(UpdateTarget.ANDROID,10)).release
            assertEquals(listOf<String?>(null),conditions)
            assertEquals(chosen, session.authorized(UpdateTarget.ANDROID,chosen))
            assertNull(session.authorized(UpdateTarget.ANDROID,chosen.copy(tag=PREVIEW_RELEASE_TAG)))
            assertEquals(chosen,session.authorized(UpdateTarget.ANDROID,chosen.copy(tag=PREVIEW_RELEASE_TAG),true))
            assertNull(session.authorized(UpdateTarget.ANDROID,chosen.copy(sha256="b".repeat(64)),true))
            response=SignedFeedResponse(304)
            session=client() // load/reverify the persisted envelope
            assertIs<UpdateCheck.Available>(session.check(UpdateTarget.ANDROID,10))
            assertEquals("\"abc\"",conditions.last())
            response=SignedFeedResponse(200,"\"old\"",envelope=signed(payload(7)))
            assertEquals(UpdateCheck.Problem(UpdateProblem.MANIFEST),session.check(UpdateTarget.WINDOWS,1))
            response=SignedFeedResponse(200,"\"different\"",envelope=signed(payload(8).replace("Cambio de idioma.","Otro texto")))
            assertEquals(UpdateCheck.Problem(UpdateProblem.MANIFEST),session.check(UpdateTarget.ANDROID,10))
            // Corrupt only the cached envelope. Watermark is preserved; no
            // conditional request or pending installer may use those bytes.
            val record=File(root,"signed-feed-v1.bin")
            val changed=record.readBytes();changed[changed.lastIndex]='!'.code.toByte();record.writeBytes(changed)
            session=client()
            assertNull(session.authorized(UpdateTarget.ANDROID,chosen))
            response=SignedFeedResponse(304)
            assertEquals(UpdateCheck.Problem(UpdateProblem.MANIFEST),session.check(UpdateTarget.ANDROID,10))
            assertNull(conditions.last())
            response=SignedFeedResponse(200,envelope=signed(payload(7)))
            assertEquals(UpdateCheck.Problem(UpdateProblem.MANIFEST),session.check(UpdateTarget.ANDROID,10))
            response=SignedFeedResponse(200,"\"new\"",envelope=signed(payload(9)))
            assertIs<UpdateCheck.Available>(session.check(UpdateTarget.ANDROID,10))
            assertEquals(chosen,session.authorized(UpdateTarget.ANDROID,chosen))
        } finally { root.deleteRecursively() }
    }

    @Test fun manualAndAutomaticBackoffSharesPersistentRetryAfter() {
        val root=Files.createTempDirectory("signed-feed-rate").toFile()
        try {
            var now=1_700_000_000_000L
            var calls=0
            var response=SignedFeedResponse(403,retryAfter="120")
            fun client() = SignedFeedSession(verifier,root,{ calls++;response },{ now })
            var session=client()
            val first=assertIs<UpdateCheck.Problem>(session.check(UpdateTarget.ANDROID,10))
            assertEquals(now+120_000L,first.retryAtMillis)
            assertEquals(first,session.check(UpdateTarget.WINDOWS,1))
            session=client()
            assertEquals(first,session.check(UpdateTarget.ANDROID,10))
            assertEquals(1,calls)
            now+=120_000
            response=SignedFeedResponse(429,retryAfter="90")
            val second=assertIs<UpdateCheck.Problem>(session.check(UpdateTarget.ANDROID,10))
            assertEquals(now+90_000L,second.retryAtMillis)
            assertEquals(second,session.check(UpdateTarget.ANDROID,10))
            assertEquals(2,calls)
            now+=90_000L
            response=SignedFeedResponse(404)
            assertEquals(UpdateCheck.Problem(UpdateProblem.SERVER),session.check(UpdateTarget.ANDROID,10))
            assertEquals(3,calls)
            response=SignedFeedResponse(200,envelope=signed(payload()))
            assertIs<UpdateCheck.Available>(session.check(UpdateTarget.ANDROID,10))
            assertEquals(4,calls)
        } finally {root.deleteRecursively()}
    }

    @Test fun initialPublicPublisherFixtureWhenExplicitlyProvided() {
        // Optional read-only interoperability test: no real manifest is
        // copied into the source tree; the caller supplies its public path.
        val path=System.getenv("CREAM_SIGNED_FEED_FIXTURE") ?: return
        val manifest=File(path).inputStream().use { productionManifestVerifier.verify(readSignedEnvelope(it)) }
        assertTrue(manifest.sequence > 0)
        assertTrue(manifest.releases(UpdateTarget.ANDROID).isNotEmpty())
        assertTrue(manifest.releases(UpdateTarget.WINDOWS).isNotEmpty())
        println("Production public-key publisher fixture verified: sequence="+manifest.sequence+
            ", Android="+manifest.releases(UpdateTarget.ANDROID).size+
            ", Windows="+manifest.releases(UpdateTarget.WINDOWS).size)
    }
}
