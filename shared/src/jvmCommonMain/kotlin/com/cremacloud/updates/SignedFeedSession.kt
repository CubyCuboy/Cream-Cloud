package com.cremacloud.updates

import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.time.ZonedDateTime
import java.time.format.DateTimeFormatter

internal data class SignedFeedResponse(
    val code: Int,
    val etag: String? = null,
    val retryAfter: String? = null,
    val envelope: ByteArray? = null
)

private data class GoodFeed(val envelope: ByteArray, val manifest: VerifiedReleaseManifest)
private data class FeedState(
    val sequence: Int = 0,
    val fingerprint: String = "",
    val retryAt: Long = 0L,
    val etag: String? = null,
    val good: GoodFeed? = null
)

private const val MAX_RETRY_MILLIS = 7 * 86_400_000L
private const val DEFAULT_RETRY_MILLIS = 300_000L
private const val CACHE_MAGIC = 0x43435531 // CCU1
private const val CACHE_VERSION = 1

private fun validETag(value: String?): String? =
    value?.takeIf {
        it.length in 2..256 && Regex("(W/)?\"[!#-~]*\"").matches(it)
    }

internal fun updateRetryAt(header: String?, now: Long): Long {
    val delta = header?.trim()?.let { value ->
        if (value.matches(Regex("[0-9]+"))) {
            (value.toLongOrNull() ?: Long.MAX_VALUE).coerceAtMost(MAX_RETRY_MILLIS / 1000L) * 1000L
        } else {
            try {
                ZonedDateTime.parse(value, DateTimeFormatter.RFC_1123_DATE_TIME).toInstant().toEpochMilli() - now
            } catch (_: Exception) { null }
        }
    } ?: DEFAULT_RETRY_MILLIS
    return now + delta.coerceIn(30_000L, MAX_RETRY_MILLIS)
}

/** One atomic, private cache record. The watermark survives invalid cached
 * envelope bytes, and only an independently verified envelope can supply ETag
 * or a download candidate. A corrupt watermark itself fails closed. */
private class FeedStore(private val directory: File?, private val verifier: SignedManifestVerifier) {
    private val file: File? get() = directory?.resolve("signed-feed-v1.bin")

    fun read(now: Long): FeedState {
        val source = file ?: return FeedState()
        if (!source.exists()) return FeedState()
        require(source.isFile && source.length() in 1..(SIGNED_FEED_MAX_BYTES + 1024L))
        return DataInputStream(source.inputStream().buffered()).use { input ->
            require(input.readInt() == CACHE_MAGIC && input.readInt() == CACHE_VERSION)
            val sequence = input.readInt()
            val fingerprint = input.readUTF()
            require(sequence >= 0 && (if (sequence == 0) fingerprint.isEmpty()
                else Regex("[0-9a-f]{64}").matches(fingerprint)))
            val retryAt = input.readLong()
            require(retryAt >= 0)
            val rawTag = input.readUTF()
            val size = input.readInt()
            require(size in 0..SIGNED_FEED_MAX_BYTES)
            val cached = ByteArray(size)
            input.readFully(cached)
            require(input.read() == -1)
            val good = if (size > 0) try {
                verifier.verify(cached).takeIf { it.sequence == sequence && it.fingerprint == fingerprint }
                    ?.let { GoodFeed(cached, it) }
            } catch (_: Exception) { null } else null
            FeedState(sequence, fingerprint, minOf(retryAt, now + MAX_RETRY_MILLIS),
                validETag(rawTag).takeIf { good != null }, good)
        }
    }

    fun write(state: FeedState) {
        val root = directory ?: return
        if (!root.isDirectory && !root.mkdirs()) throw IOException("Cannot open update cache")
        val target = root.resolve("signed-feed-v1.bin")
        val temporary = File.createTempFile("signed-feed-", ".part", root)
        try {
            FileOutputStream(temporary).use { stream ->
                val output = DataOutputStream(stream.buffered())
                output.writeInt(CACHE_MAGIC)
                output.writeInt(CACHE_VERSION)
                output.writeInt(state.sequence)
                output.writeUTF(state.fingerprint)
                output.writeLong(state.retryAt)
                output.writeUTF(state.etag.orEmpty())
                val envelope = state.good?.envelope ?: ByteArray(0)
                output.writeInt(envelope.size)
                output.write(envelope)
                output.flush()
                stream.fd.sync()
            }
            try {
                Files.move(temporary.toPath(), target.toPath(),
                    StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
            } catch (_: AtomicMoveNotSupportedException) {
                Files.move(temporary.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING)
            }
        } finally { temporary.delete() }
    }
}

/** Shared request gate for manual/automatic checks, both companion targets,
 * persisted anti-rollback state and verified ETag reuse. The transport is
 * injectable so host tests never contact the real update service. */
internal class SignedFeedSession(
    verifier: SignedManifestVerifier,
    cacheDirectory: File?,
    private val fetch: (String?) -> SignedFeedResponse,
    private val now: () -> Long = System::currentTimeMillis
) {
    private val validator = verifier
    private val store = FeedStore(cacheDirectory, verifier)
    private var current: FeedState? = null
    private var durable = true

    private fun state(): FeedState = current ?: store.read(now()).also { current = it }

    private fun save(next: FeedState): Boolean {
        current = next
        durable = false
        return try {
            store.write(next)
            durable = true
            true
        } catch (_: Exception) { false }
    }

    @Synchronized
    fun check(target: UpdateTarget, installed: Int): UpdateCheck {
        val previous = try { state() } catch (_: Exception) {
            return UpdateCheck.Problem(UpdateProblem.MANIFEST)
        }
        val instant = now()
        if (instant < previous.retryAt) return UpdateCheck.Problem(UpdateProblem.SERVER, previous.retryAt)
        val response = try { fetch(previous.etag.takeIf { previous.good != null }) }
        catch (cancel: kotlinx.coroutines.CancellationException) { throw cancel }
        catch (_: IOException) { return UpdateCheck.Problem(UpdateProblem.NETWORK) }
        catch (_: Exception) { return UpdateCheck.Problem(UpdateProblem.MANIFEST) }
        return when (response.code) {
            403, 429 -> {
                val retry = updateRetryAt(response.retryAfter, instant)
                // Even if the disk is full the in-process request gate waits.
                save(previous.copy(retryAt = retry))
                UpdateCheck.Problem(UpdateProblem.SERVER, retry)
            }
            304 -> {
                val cached = previous.good
                if (cached == null || previous.etag == null ||
                    cached.manifest.sequence != previous.sequence ||
                    cached.manifest.fingerprint != previous.fingerprint ||
                    (response.etag != null && validETag(response.etag) != previous.etag))
                    UpdateCheck.Problem(UpdateProblem.MANIFEST)
                else if (!durable && !save(previous)) UpdateCheck.Problem(UpdateProblem.MANIFEST)
                else cached.manifest.check(target, installed)
            }
            200 -> {
                val bytes = response.envelope ?: return UpdateCheck.Problem(UpdateProblem.MANIFEST)
                val manifest = try { validator.verify(bytes) }
                catch (_: Exception) { return UpdateCheck.Problem(UpdateProblem.MANIFEST) }
                if (manifest.sequence < previous.sequence ||
                    (manifest.sequence == previous.sequence && manifest.fingerprint != previous.fingerprint))
                    return UpdateCheck.Problem(UpdateProblem.MANIFEST)
                val next = FeedState(manifest.sequence, manifest.fingerprint, 0,
                    validETag(response.etag), GoodFeed(bytes.copyOf(), manifest))
                if (!save(next)) UpdateCheck.Problem(UpdateProblem.MANIFEST)
                else manifest.check(target, installed)
            }
            else -> UpdateCheck.Problem(UpdateProblem.SERVER)
        }
    }

    /** Return the signed catalog's spelling of an already authorized package.
     * Legacy state had no tag. It may be upgraded only by matching the exact
     * signed version/build/name/length/checksum, never by trusting that older
     * unsigned metadata or initiating an installer from it. */
    @Synchronized
    fun authorized(target: UpdateTarget, candidate: UpdateRelease, legacyTag: Boolean = false): UpdateRelease? {
        val active = try { state() } catch (_: Exception) { return null }
        if (!durable) return null
        return active.good?.manifest?.releases(target)?.firstOrNull { release ->
            release.version == candidate.version && release.build == candidate.build &&
                release.file == candidate.file && release.bytes == candidate.bytes &&
                release.sha256 == candidate.sha256 && (legacyTag || release.tag == candidate.tag)
        }
    }
}
