package com.cremacloud.updates

import com.cremacloud.core.JsonCodec
import com.cremacloud.core.JsonValue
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
    private const val releasesApi = "https://api.github.com/repos/CubyCuboy/Cream-Cloud/releases?per_page=20"
    private const val manifestName = "creamcloud-updates.properties"
    private val androidTag = Regex("android-v([0-9]{1,4})[.]([0-9]{1,4})[.]([0-9]{1,4})-beta[.]([1-9][0-9]{0,3})")
    private val allowedHosts = setOf("github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com")

    internal fun newestAndroidTag(releases: String): String? {
        val list = (JsonCodec.parse(releases) as? JsonValue.Arr)?.items ?: error("Invalid releases list")
        val compare = compareBy<MatchResult>({ it.groupValues[1].toInt() }, { it.groupValues[2].toInt() },
            { it.groupValues[3].toInt() }, { it.groupValues[4].toInt() })
        return list.asSequence().mapNotNull { it as? JsonValue.Obj }
            .filter { it.boolOrNull("draft") == false && it.boolOrNull("prerelease") == true }
            .filter { release -> release.arrayOrNull("assets")?.items?.any {
                (it as? JsonValue.Obj)?.stringOrNull("name") == manifestName
            } == true }
            .mapNotNull { release -> release.stringOrNull("tag_name")?.let(androidTag::matchEntire) }
            .maxWithOrNull(compare)?.value
    }

    private fun asset(tag: String, file: String): String {
        require(androidTag.matches(tag))
        return "$RELEASES_PAGE/download/$tag/$file"
    }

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

    suspend fun download(
        directory: File, target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
    ): String? = withContext(Dispatchers.IO) {
        val context = currentCoroutineContext()
        var temporary: File? = null
        try {
            require(release.file.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]" + target.extension)) &&
                ".." !in release.file && release.bytes in 1..1_073_741_824L &&
                release.version.length <= 32 && release.version.matches(Regex("[0-9]+[.][0-9]+([.][0-9]+)?")))
            val folder = directory.canonicalFile
            if (!folder.isDirectory && !folder.mkdirs()) return@withContext null
            val targetFile = File(folder, "CreamCloud-" + release.version + "." + target.extension)
            require(targetFile.canonicalFile.parentFile == folder)
            if (targetFile.exists()) return@withContext null
            var request = Request.Builder().url(asset(release.tag, release.file)).build()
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

    fun readManifest(input: InputStream, limit: Int = maxManifest): String {
        val bytes = ByteArrayOutputStream()
        val buffer = ByteArray(2048)
        while (true) {
            val size = input.read(buffer)
            if (size == -1) break
            require(bytes.size() + size <= limit)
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
        if (build <= installed) return UpdateCheck.Current
        val version = data.getProperty(prefix + "version").orEmpty()
        val file = data.getProperty(prefix + "file").orEmpty()
        val sha = data.getProperty(prefix + "sha256").orEmpty()
        val bytes = data.getProperty(prefix + "bytes")?.toLongOrNull() ?: 0L
        val notes = data.getProperty(prefix + "notes").orEmpty()
        require(version.matches(Regex("[0-9]+[.][0-9]+([.][0-9]+)?")) && version.length <= 32)
        require(file.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,90}[.]" + target.extension)) && ".." !in file)
        require(sha.matches(Regex("[0-9a-fA-F]{64}")) && bytes in 1..1_073_741_824L)
        require(notes.length <= 4000)
        return UpdateCheck.Available(UpdateRelease(version, build, notes, file, bytes, sha.lowercase()))
    }

    suspend fun check(target: UpdateTarget, installed: Int?): UpdateCheck = withContext(Dispatchers.IO) {
        if (installed == null) return@withContext UpdateCheck.Unsupported
        try {
            val listRequest = Request.Builder().url(releasesApi)
                .header("Accept", "application/vnd.github+json").build()
            val tag = client.newCall(listRequest).execute().use { response ->
                if (!response.isSuccessful) return@withContext UpdateCheck.Failed
                val body = response.body ?: return@withContext UpdateCheck.Failed
                body.byteStream().use { newestAndroidTag(readManifest(it, 524288)) }
            } ?: return@withContext UpdateCheck.NoChannel
            var request = Request.Builder().url(asset(tag, manifestName)).build()
            repeat(4) {
                val url = request.url
                trusted(request)
                client.newCall(request).execute().use { response ->
                    when {
                        response.code == 404 -> return@withContext UpdateCheck.NoChannel
                        response.isRedirect -> {
                            val next = response.header("Location")?.let(url::resolve) ?: error("Missing redirect")
                            request = Request.Builder().url(next).build()
                        }
                        response.isSuccessful -> {
                            val body = response.body ?: error("Missing manifest")
                            val result = body.byteStream().use { parse(readManifest(it), target, installed) }
                            if (result is UpdateCheck.Available) {
                                val prefix = tag.removePrefix("android-v").substringBefore("-beta.")
                                require(prefix == result.release.version)
                                return@withContext UpdateCheck.Available(result.release.copy(tag = tag))
                            }
                            return@withContext result
                        }
                        else -> return@withContext UpdateCheck.Failed
                    }
                }
            }
            UpdateCheck.Failed
        } catch (_: java.io.IOException) {
            UpdateCheck.Failed
        } catch (_: IllegalArgumentException) {
            UpdateCheck.Failed
        } catch (_: IllegalStateException) {
            UpdateCheck.Failed
        }
    }
}
