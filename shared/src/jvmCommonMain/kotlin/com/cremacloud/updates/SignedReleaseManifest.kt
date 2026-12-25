package com.cremacloud.updates

import com.cremacloud.core.JsonCodec
import com.cremacloud.core.JsonValue
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction
import java.security.KeyFactory
import java.security.MessageDigest
import java.security.Signature
import java.security.interfaces.RSAPublicKey
import java.security.spec.X509EncodedKeySpec
import java.util.Base64

internal const val STATIC_UPDATE_FEED = "https://cubycuboy.github.io/Cream-Cloud/updates.json"
internal const val SIGNED_FEED_MAX_BYTES = 512 * 1024
internal const val RELEASE_PUBLIC_KEY_ID = "258d02f1a2ec14d80b3262fc862e6dbce1393562c019cf439991c638d49675a4"
private const val releasePublicSpki = "MIIBojANBgkqhkiG9w0BAQEFAAOCAY8AMIIBigKCAYEAkVl3TCf/kw9w2Y2mDBsiv7mXqord7gES/LYSM323of6qZLhCxr41aOXm+47X1Vw+pWcDW52L/ootsYM86Rk6FIeD1z0JLAGsYIEoy/LL2v1Ha6htHp9h6cmFHGaNhMT8HSClrwFaz4FHGszzyq3fbyYIdYW/XJECfQlS58q9Xvl9u6zpyGCoRWPu0O7i1GH9iY08m3tPCtEhn5pWtdH7QG0cTy3NBs1+TXVz+AbZazpxaT61MQ9ETMWVF5BqZYi2MgMni1pqQTwViYjevl/YVrapXW/NwiG0O0BeP98UlIi/sG89Mso8KG2fBHz5VIKeXV8DcURMzLU2KA0ElZIsv+2tdG0j6EmIizMWhoQ9Gw8b+IeyFGA21Ir9PzqzaLcs+Qpe07FeidX9nk+I736zw60CZ9B1p6lmEqmp0fdb4nFByGWiuUz1B6NMDljjtnJoq1fN+UfY9xEsGZeYy4yPq9TrAahiJ5krKI1Xl+1M1oZYrDGtI/xFTAsxs+10R1vNAgMBAAE="

/** Only an authenticated, complete catalog reaches the production UI. */
internal data class VerifiedReleaseManifest(
    val sequence: Int,
    val publishedAt: Long,
    val fingerprint: String,
    val byTarget: Map<UpdateTarget, List<UpdateRelease>>
) {
    fun releases(target: UpdateTarget): List<UpdateRelease> = byTarget.getValue(target)

    fun check(target: UpdateTarget, installed: Int): UpdateCheck {
        val catalog = releases(target)
        val newest = catalog.lastOrNull() ?: return UpdateCheck.NoChannel
        return if (newest.build > installed) UpdateCheck.Available(newest, catalog)
        else UpdateCheck.CatalogCurrent(catalog)
    }
}

internal fun sha256Hex(bytes: ByteArray): String =
    MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

internal fun readSignedEnvelope(input: InputStream): ByteArray {
    val result = ByteArrayOutputStream()
    val chunk = ByteArray(4096)
    while (true) {
        val n = input.read(chunk)
        if (n < 0) break
        require(n > 0 && result.size() + n <= SIGNED_FEED_MAX_BYTES) { "Manifest size limit" }
        result.write(chunk, 0, n)
    }
    return result.toByteArray()
}

private fun utf8Strict(bytes: ByteArray): String = Charsets.UTF_8.newDecoder()
    .onMalformedInput(CodingErrorAction.REPORT)
    .onUnmappableCharacter(CodingErrorAction.REPORT)
    .decode(ByteBuffer.wrap(bytes)).toString()

private fun canonicalBase64(text: String): ByteArray {
    require(text.isNotEmpty() && text.length % 4 == 0 && text.length <= SIGNED_FEED_MAX_BYTES)
    val result = Base64.getDecoder().decode(text)
    require(Base64.getEncoder().encodeToString(result) == text) { "Noncanonical base64" }
    return result
}

internal class SignedManifestVerifier(spki: ByteArray, private val keyId: String) {
    private val key: RSAPublicKey

    init {
        require(Regex("[0-9a-f]{64}").matches(keyId) && sha256Hex(spki) == keyId)
        key = KeyFactory.getInstance("RSA").generatePublic(X509EncodedKeySpec(spki)) as? RSAPublicKey
            ?: throw IllegalArgumentException("RSA public key required")
        require(key.modulus.bitLength() == 3072)
    }

    fun verify(envelope: ByteArray): VerifiedReleaseManifest {
        require(envelope.size in 1..SIGNED_FEED_MAX_BYTES)
        val outer = JsonCodec.parseStrictObject(utf8Strict(envelope))
        outer.requireKeys("schema", "alg", "keyId", "payload", "signature")
        require(outer.positiveInteger("schema", 1L) == 1L &&
            outer.string("alg") == "RS256" && outer.string("keyId") == keyId)
        val payload = canonicalBase64(outer.string("payload"))
        val signature = canonicalBase64(outer.string("signature"))
        require(signature.size == 384)
        val valid = Signature.getInstance("SHA256withRSA").apply {
            initVerify(key)
            update(payload)
        }.verify(signature)
        require(valid) { "Invalid manifest signature" }

        // Parse only the exact verified UTF-8 bytes; do not reserialize,
        // normalize whitespace, or trust any payload metadata before RSA.
        val inner = JsonCodec.parseStrictObject(utf8Strict(payload))
        inner.requireKeys("schema", "sequence", "publishedAt", "channels")
        require(inner.positiveInteger("schema", 1L) == 1L)
        val sequence = inner.positiveInteger("sequence", Int.MAX_VALUE.toLong()).toInt()
        val publishedAt = inner.positiveInteger("publishedAt", 253_402_300_799L)
        val channels = inner.objOrNull("channels") ?: throw IllegalArgumentException("Missing channels")
        channels.requireKeys("wiiu", "android", "windows")
        // The independent native Wii U updater validates its own release
        // objects. On companions only their bounded array/object shape is used.
        val native = channels.requireArray("wiiu")
        require(native.size <= 64 && native.all { it is JsonValue.Obj })
        val byTarget = UpdateTarget.entries.associateWith { target ->
            val entries = channels.requireArray(target.key)
            require(entries.size <= 21)
            entries.map { entry ->
                val item = entry as? JsonValue.Obj ?: throw IllegalArgumentException("Expected release object")
                item.requireKeys("version", "build", "label", "notes", "file", "bytes", "sha256", "tag")
                val release = UpdateRelease(
                    version = item.string("version"),
                    build = item.positiveInteger("build", Int.MAX_VALUE.toLong()).toInt(),
                    notes = item.string("notes"), file = item.string("file"),
                    bytes = item.positiveInteger("bytes", 1_073_741_824L),
                    sha256 = item.string("sha256").lowercase(),
                    label = item.string("label"), tag = item.string("tag")
                )
                require(validUpdateRelease(release, target)) { "Invalid release metadata" }
                release
            }.also { catalog ->
                require(catalog.zipWithNext().all { (a,b) -> a.build < b.build }) { "Invalid release history order" }
            }
        }
        return VerifiedReleaseManifest(sequence, publishedAt, sha256Hex(payload), byTarget)
    }
}

internal val productionManifestVerifier: SignedManifestVerifier by lazy {
    SignedManifestVerifier(Base64.getDecoder().decode(releasePublicSpki), RELEASE_PUBLIC_KEY_ID)
}

private fun JsonValue.Obj.requireKeys(vararg names: String) {
    require(entries.keys == names.toSet()) { "Unknown/missing manifest fields" }
}

private fun JsonValue.Obj.requireArray(name: String): List<JsonValue> =
    arrayOrNull(name)?.items ?: throw IllegalArgumentException("Missing release array")

private fun JsonValue.Obj.positiveInteger(name: String, maximum: Long): Long {
    val raw = (entries[name] as? JsonValue.Num)?.raw ?: throw IllegalArgumentException("Expected integer")
    require(raw.length <= 16 && Regex("[1-9][0-9]*").matches(raw))
    val value = raw.toLongOrNull() ?: throw IllegalArgumentException("Integer overflow")
    require(value in 1..maximum)
    return value
}
