package com.cremacloud.testtransfer

import com.cremacloud.core.tr
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import java.io.File
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

private fun ffmpegExecutable(): File? {
    fun executable(path: String?) = path?.let(::File)?.takeIf { it.isFile && it.canExecute() }
    executable(System.getenv("CREAMCLOUD_FFMPEG"))?.let { return it }
    // Optional independently installed helper; never bundled in the app, or downloaded at runtime.
    if (System.getProperty("os.name").startsWith("Windows", true)) {
        System.getenv("LOCALAPPDATA")?.let { executable(File(it, "CreamCloud/Tools/ffmpeg.exe").path)?.let { exe -> return exe } }
    }
    val filename = if (System.getProperty("os.name").startsWith("Windows", true)) "ffmpeg.exe" else "ffmpeg"
    return System.getenv("PATH").orEmpty().split(File.pathSeparatorChar)
        .filter { it.isNotBlank() }
        .firstNotNullOfOrNull { executable(File(it.trim('"'), filename).path) }
}

internal actual suspend fun canConvertWiiUVideo(): Boolean = withContext(Dispatchers.IO) {
    ffmpegExecutable() != null
}

internal actual suspend fun convertWiiUVideo(file: PickedTestFile, onProgress: (Float?) -> Unit): PickedTestFile =
    withContext(Dispatchers.IO) {
        val cli = ffmpegExecutable() ?: error(tr("wiiu_video_ffmpeg_missing"))
        val temp = java.nio.file.Files.createTempDirectory("creamcloud-wiiu-video-").toFile()
        val ext = file.filename.substringAfterLast('.', "").lowercase().filter { it.isLetterOrDigit() }.take(8)
        val source = File(temp, "source.${ext.ifBlank { "bin" }}")
        val output = File(temp, "converted.mp4")
        val log = File(temp, "ffmpeg.log")
        var process: Process? = null
        try {
            source.writeBytes(file.bytes)
            val args = mutableListOf(
                cli.absolutePath, "-hide_banner", "-nostdin", "-n", "-protocol_whitelist", "file,pipe",
                "-i", source.absolutePath,
                "-map", "0:v:0", "-map", "0:a:0?", "-sn", "-dn",
                "-vf", "scale=w='min(iw,if(gt(ih,iw),720,1280))':h='min(ih,if(gt(ih,iw),1280,720))':force_original_aspect_ratio=decrease:force_divisible_by=2,fps=30",
                "-c:v", "libx264", "-profile:v", "high", "-level:v", "4.0", "-pix_fmt", "yuv420p",
                "-preset", "fast", "-crf", "23", "-c:a", "aac", "-ac", "2", "-b:a", "128k",
                "-movflags", "+faststart", "-map_metadata", "-1", "-progress", "pipe:1", "-nostats",
                output.absolutePath
            )
            onProgress(null)
            val running = ProcessBuilder(args).redirectError(log).start()
            process = running
            // FFmpeg's progress timestamps are machine-readable. Duration is read from stderr only if available.

            val progressTimestamp = java.util.concurrent.atomic.AtomicLong(-1L)
            val reader = thread(isDaemon = true, name = "CreamCloud-ffmpeg-progress") {
                runCatching {
                    running.inputStream.bufferedReader().useLines { lines ->
                        lines.forEach { line ->
                            if (line.startsWith("out_time_us=")) {
                                line.substringAfter('=').toLongOrNull()?.let(progressTimestamp::set)
                            }
                        }
                    }
                }
            }
            val started = System.nanoTime()
            var durationUs: Long? = null
            while (!running.waitFor(100, TimeUnit.MILLISECONDS)) {
                currentCoroutineContext().ensureActive()
                check(System.nanoTime() - started < TimeUnit.MINUTES.toNanos(30)) { tr("wiiu_video_timeout") }
                check(!output.isFile || output.length() <= WIIU_COPY_MAX_BYTES) { tr("wiiu_video_too_large") }
                if (durationUs == null && log.isFile) {
                    durationUs = runCatching {
                        val match = Regex("Duration: (\\d+):(\\d+):(\\d+(?:\\.\\d+)?)").find(log.bufferedReader().use { reader -> CharArray(32_768).let { chars ->
                            val n = reader.read(chars)
                            if (n < 0) "" else String(chars, 0, n)
                        } })
                        match?.let { ((it.groupValues[1].toDouble() * 3600 + it.groupValues[2].toDouble() * 60 + it.groupValues[3].toDouble()) * 1_000_000).toLong() }
                    }.getOrNull()?.takeIf { it > 0 }
                }
                val timestamp = progressTimestamp.get()
                if (durationUs != null && timestamp >= 0L) onProgress((timestamp.toDouble() / durationUs).toFloat().coerceIn(0f, .99f))
            }
            reader.join(1000)
            check(running.exitValue() == 0 && output.isFile && output.length() > 0) { tr("wiiu_video_convert_failed") }
            check(output.length() <= WIIU_COPY_MAX_BYTES) { tr("wiiu_video_too_large") }
            currentCoroutineContext().ensureActive()
            onProgress(1f)
            PickedTestFile(compatibleVideoFilename(file.filename), "video/mp4", output.readBytes())
        } finally {
            process?.takeIf { it.isAlive }?.let {
                it.destroy()
                if (!it.waitFor(500, TimeUnit.MILLISECONDS)) it.destroyForcibly().waitFor(500, TimeUnit.MILLISECONDS)
            }
            // All three files are exclusively created by this conversion in an OS-owned temporary directory.
            source.delete()
            output.delete()
            log.delete()
            temp.delete()
        }
    }
