package com.cremacloud.testtransfer
import java.nio.file.Files
import java.io.File
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.runBlocking
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue
import kotlin.test.assertContentEquals

class WiiUVideoConversionIntegrationTest {
    @Test fun realDesktopConversionWhenOptionalFfmpegIsInstalled() = runBlocking {
        if (!canConvertWiiUVideo()) return@runBlocking
        val configured = System.getenv("CREAMCLOUD_FFMPEG")?.let(::File)?.takeIf { it.isFile }
        val local = System.getenv("LOCALAPPDATA")?.let { File(it,"CreamCloud/Tools/ffmpeg.exe") }?.takeIf { it.isFile }
        val name = if (System.getProperty("os.name").startsWith("Windows", true)) "ffmpeg.exe" else "ffmpeg"
        val exe = configured ?: local ?: System.getenv("PATH").orEmpty().split(File.pathSeparator)
            .filter { it.isNotBlank() }.map { File(it.trim('"'), name) }.first { it.isFile }
        val temp = Files.createTempDirectory("cream-wiiu-test-").toFile()
        val source = File(temp, "original.avi")
        val output = File(temp, "output.mp4")
        fun run(vararg args: String): String {
            val p = ProcessBuilder(listOf(exe.absolutePath, "-hide_banner", "-nostdin") + args)
                .redirectErrorStream(true).start()
            val result = p.inputStream.bufferedReader().use { it.readText() }
            check(p.waitFor(30, TimeUnit.SECONDS) && p.exitValue() == 0) { result }
            return result
        }
        try {
            run("-f", "lavfi", "-i", "testsrc2=size=1440x810:rate=15", "-f", "lavfi", "-i",
                "sine=frequency=1000:sample_rate=44100", "-t", "0.6", "-c:v", "mpeg4", "-c:a", "pcm_s16le", source.absolutePath)
            val bytes = source.readBytes()
            val progress = mutableListOf<Float?>()
            val copy = convertWiiUVideo(PickedTestFile("original.avi", "video/x-msvideo", bytes)) { progress.add(it) }
            assertEquals("original - Wii U.mp4", copy.filename)
            assertEquals("video/mp4", copy.mimeType)
            assertContentEquals(bytes,source.readBytes())
            assertTrue(copy.bytes.isNotEmpty())
            assertEquals(1f,progress.last())
            output.writeBytes(copy.bytes)
            val probe = run("-i", output.absolutePath, "-f", "null", "-")
            assertTrue(probe.contains("Video: h264", ignoreCase = true), probe)
            assertTrue(probe.contains("Audio: aac", ignoreCase = true), probe)
            assertTrue(probe.contains("1280x720"), probe)
            assertTrue(probe.contains("30 fps"), probe)
        } finally {
            source.delete()
            output.delete()
            temp.delete()
        }
    }
}
