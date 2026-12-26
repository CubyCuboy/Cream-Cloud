package com.cremacloud.updates

import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.io.OutputStream
import java.io.File
import java.security.MessageDigest
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import java.io.StringReader
import java.util.Properties
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import okhttp3.OkHttpClient
import okhttp3.Request
import java.util.concurrent.TimeUnit

internal object ReleaseFeed {
    private const val maxManifest = 32768
    // The old properties parser below is retained solely for legacy-format
    // tests and is never consulted by the production updater.
    private val sessions = mutableMapOf<String, SignedFeedSession>()
    private val allowedHosts = setOf("github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com")

    private val client by lazy {
        OkHttpClient.Builder()
            .followRedirects(false)
            .connectTimeout(8, TimeUnit.SECONDS)
            .readTimeout(10, TimeUnit.SECONDS)
            .callTimeout(15, TimeUnit.SECONDS)
            .build()
    }

    private val packageClient by lazy {
        client.newBuilder().callTimeout(10, TimeUnit.MINUTES).readTimeout(20, TimeUnit.SECONDS).build()
    }

    private fun fetchSignedFeed(etag: String?): SignedFeedResponse {
        val builder = Request.Builder().url(STATIC_UPDATE_FEED)
            .header("Accept", "application/json")
        if (etag != null) builder.header("If-None-Match", etag)
        // This fixed Firebase Hosting URL has no redirect fallback and no GitHub API
        // token. The asset client below separately handles normal CDN redirects.
        return client.newCall(builder.build()).execute().use { response ->
            val envelope = if (response.code == 200) {
                val body = response.body ?: throw IllegalArgumentException("Missing update manifest")
                require(body.contentLength() <= SIGNED_FEED_MAX_BYTES)
                body.byteStream().use(::readSignedEnvelope)
            } else null
            SignedFeedResponse(response.code, response.header("ETag"), response.header("Retry-After"), envelope)
        }
    }

    @Synchronized
    private fun session(directory: File): SignedFeedSession =
        sessions.getOrPut(directory.canonicalPath) {
            SignedFeedSession(productionManifestVerifier, directory.canonicalFile, ::fetchSignedFeed)
        }

    internal fun packageUrl(target: UpdateTarget, release: UpdateRelease): String {
        require(validUpdateRelease(release, target))
        return RELEASES_PAGE + "/download/" + release.tag + "/" + release.file
    }

    internal fun authorizedCachedRelease(directory: File, target: UpdateTarget, release: UpdateRelease,
        legacyTag: Boolean = false): UpdateRelease? =
        try { session(directory).authorized(target, release, legacyTag) } catch (_: Exception) { null }

    private fun trusted(request: Request) {
        val url = request.url
        require(url.isHttps && url.host in allowedHosts && url.port == 443 &&
            url.username.isEmpty() && url.password.isEmpty())
    }

    internal fun copyChecked(
        input: InputStream, output: OutputStream, release: UpdateRelease, progress: (Long) -> Unit
    ): Boolean {
        val hash = MessageDigest.getInstance("SHA-256")
        val buffer = ByteArray(65536)
        var offset = 0L
        var tick = 0L
        while (true) {
            val n = input.read(buffer)
            if (n < 0) break
            offset += n
            if (offset > release.bytes) return false
            hash.update(buffer, 0, n)
            output.write(buffer, 0, n)
            if (offset - tick >= 262144 || offset == release.bytes) {
                tick = offset
                progress(offset)
            }
        }
        return offset == release.bytes &&
            hash.digest().joinToString("") { "%02x".format(it) } == release.sha256
    }

    internal fun verifiedLocal(directory: File, target: UpdateTarget, release: UpdateRelease, chosen: File): Boolean {
        if (!release.version.matches(Regex("[0-9]+[.][0-9]+([.][0-9]+)?")) ||
            release.bytes !in 1..1_073_741_824L) return false
        val root = directory.canonicalFile
        val wanted = File(root, "CreamCloud-" + release.version + "-" + release.build + "." + target.extension)
        if (chosen.canonicalFile != wanted || wanted.canonicalFile != wanted || !wanted.isFile ||
            wanted.length() != release.bytes) return false
        val sink = object : OutputStream() {
            override fun write(b: Int) = Unit
            override fun write(b: ByteArray, off: Int, len: Int) = Unit
        }
        return wanted.inputStream().use { copyChecked(it, sink, release) {} }
    }

    suspend fun download(
        directory: File, cacheDirectory: File, target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
    ): String? = withContext(Dispatchers.IO) {
        val context = currentCoroutineContext()
        var temporary: File? = null
        try {
            require(authorizedCachedRelease(cacheDirectory, target, release) != null)
            val packageUrl = packageUrl(target, release)
            val folder = directory.canonicalFile
            if (!folder.isDirectory && !folder.mkdirs()) return@withContext null
            val targetFile = File(folder, "CreamCloud-" + release.version + "-" + release.build + "." + target.extension)
            require(targetFile.canonicalFile.parentFile == folder)
            if (targetFile.exists()) return@withContext targetFile.absolutePath.takeIf {
                verifiedLocal(folder, target, release, targetFile)
            }
            var request = Request.Builder().url(packageUrl).build()
            repeat(4) {
                context.ensureActive()
                trusted(request)
                packageClient.newCall(request).execute().use { response ->
                    if (response.isRedirect) {
                        val next = response.header("Location")?.let(request.url::resolve) ?: return@withContext null
                        request = Request.Builder().url(next).build()
                    } else {
                        if (!response.isSuccessful) return@withContext null
                        val body = response.body ?: return@withContext null
                        val announced = body.contentLength()
                        if (announced >= 0 && announced != release.bytes) return@withContext null
                        val file = File.createTempFile("creamcloud-", ".part", folder)
                        temporary = file
                        val verified = body.byteStream().use { input ->
                            file.outputStream().use { output ->
                                copyChecked(input, output, release) {
                                    context.ensureActive()
                                    progress(it)
                                }
                            }
                        }
                        context.ensureActive()
                        if (!verified || targetFile.exists()) return@withContext null
                        // Same directory: never expose an incomplete file or launch it here.
                        java.nio.file.Files.move(file.toPath(), targetFile.toPath())
                        temporary = null
                        return@withContext targetFile.absolutePath
                    }
                }
            }
            null
        } catch (_: java.io.IOException) {
            null
        } catch (_: IllegalArgumentException) {
            null
        } finally {
            temporary?.delete()
        }
    }

    fun readManifest(input: InputStream): String {
        val bytes = ByteArrayOutputStream()
        val buffer = ByteArray(2048)
        while (true) {
            val size = input.read(buffer)
            if (size == -1) break
            require(bytes.size() + size <= maxManifest)
            bytes.write(buffer, 0, size)
        }
        return bytes.toString(Charsets.UTF_8.name())
    }

    fun parse(body: String, target: UpdateTarget, installed: Int): UpdateCheck {
        require(body.length <= maxManifest)
        val data = Properties().apply { load(StringReader(body)) }
        require(data.getProperty("schema") == "1")
        val prefix = target.key + "."
        val build = data.getProperty(prefix + "build")?.toIntOrNull()
            ?: return if (data.stringPropertyNames().none { it.startsWith(prefix) }) UpdateCheck.NoChannel
                      else UpdateCheck.Failed
        require(build > 0)
        val current = parseEntry(data, prefix, target, build)
        val count = data.getProperty(prefix + "history.count")?.let {
            val n = it.toIntOrNull(); require(n != null && n in 0..20); n
        } ?: 0
        val history = (1..count).map { index ->
            val entry = prefix + "history." + index + "."
            val historicBuild = data.getProperty(entry + "build")?.toIntOrNull()
            require(historicBuild != null && historicBuild in 1 until build)
            parseEntry(data, entry, target, historicBuild)
        }
        require(history.map { it.build }.distinct().size == history.size)
        val catalog = (history + current).sortedBy { it.build }
        if (build <= installed) return if (count == 0) UpdateCheck.Current else UpdateCheck.CatalogCurrent(catalog)
        return UpdateCheck.Available(current, catalog)
    }

    private fun parseEntry(data: Properties, prefix: String, target: UpdateTarget, build: Int): UpdateRelease {
        val version = data.getProperty(prefix + "version").orEmpty()
        val file = data.getProperty(prefix + "file").orEmpty()
        val sha = data.getProperty(prefix + "sha256").orEmpty()
        val bytes = data.getProperty(prefix + "bytes")?.toLongOrNull() ?: 0L
        val notes = data.getProperty(prefix + "notes").orEmpty()
        require(version.matches(Regex("[0-9]+[.][0-9]+([.][0-9]+)?")) && version.length <= 32)
        require(file.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]" + target.extension)) && ".." !in file)
        require(sha.matches(Regex("[0-9a-fA-F]{64}")) && bytes in 1..1_073_741_824L)
        require(notes.length <= 4000)
        val label = data.getProperty(prefix + "label", version)
        require(label.length in 1..48 && label.matches(Regex("[A-Za-z0-9 ._-]+")))
        return UpdateRelease(version, build, notes, file, bytes, sha.lowercase(), label)
    }

    suspend fun check(directory: File, target: UpdateTarget, installed: Int?): UpdateCheck = withContext(Dispatchers.IO) {
        if (installed == null) return@withContext UpdateCheck.Unsupported
        try { session(directory).check(target, installed) }
        catch (cancel: kotlinx.coroutines.CancellationException) { throw cancel }
        catch (_: Exception) { UpdateCheck.Problem(UpdateProblem.MANIFEST) }
    }
}
