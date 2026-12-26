package com.cremacloud.core

import java.io.File
import java.net.URI
import javax.sound.sampled.*
import javax.swing.JFileChooser
import javax.swing.SwingUtilities
import javax.swing.filechooser.FileNameExtensionFilter
import kotlinx.coroutines.*
import kotlin.coroutines.resume

internal actual suspend fun pickWorkspaceMusic(): WorkspaceMusicTrack? = suspendCancellableCoroutine { continuation ->
    SwingUtilities.invokeLater {
        if (!continuation.isActive) return@invokeLater
        val track = runCatching {
            val chooser = JFileChooser().apply {
                dialogTitle = tr("desktop_music_choose")
                fileFilter = FileNameExtensionFilter(tr("desktop_music_filter"), "wav", "aiff", "aif", "au")
                isAcceptAllFileFilterUsed = false
            }
            if (chooser.showOpenDialog(null) == JFileChooser.APPROVE_OPTION)
                chooser.selectedFile.let { WorkspaceMusicTrack(it.absolutePath, it.name) } else null
        }.getOrNull()
        if (continuation.isActive) continuation.resume(track)
    }
}

private class DesktopMusic(level: Float, private val mixGain: Float) : WorkspaceMusicPlayback {
    @Volatile var gain = level.coerceIn(0f, 1f) * mixGain
    @Volatile var looping = true
    override fun setLoop(enabled: Boolean) { looping = enabled }
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    override fun setVolume(level: Float) { gain = level.coerceIn(0f, 1f) * mixGain }
    override fun close() { scope.cancel() }
}

internal actual fun startWorkspaceMusic(
    track: WorkspaceMusicTrack, level: Float, onFailure: () -> Unit
): WorkspaceMusicPlayback {
    val bundled = isBundledWorkspaceTrack(track)
    val handle = DesktopMusic(level, if (bundled) wiiUMusicMixGain else 1f)
    handle.scope.launch {
        try {
            val uri = if (bundled) URI(wiiUAudioUri(checkNotNull(bundledMusicAsset(track)))).toURL() else {
                val file = File(track.location)
                check(file.isFile && file.extension.lowercase() in setOf("wav", "aiff", "aif", "au"))
                file.toURI().toURL()
            }
            // Keep the same mixer line across loop boundaries. Draining and opening
            // a new output device on every wrap used to leave a short silent gap.
            AudioSystem.getAudioInputStream(uri).use { probe ->
                val original = probe.format
                check(original.channels in 1..2 && original.sampleRate in 8000f..192000f)
                val pcm = AudioFormat(original.sampleRate, 16, original.channels, true, false)
                AudioSystem.getSourceDataLine(pcm).use { line ->
                    line.open(pcm)
                    line.start()
                    val buffer = ByteArray(8192)
                    var first = true
                    do {
                        val raw = if (first) probe else AudioSystem.getAudioInputStream(uri)
                        first = false
                        AudioSystem.getAudioInputStream(pcm, raw).use { input ->
                            var decodedAudio = false
                            while (isActive) {
                                val n = input.read(buffer)
                                if (n <= 0) break
                                decodedAudio = true
                                val gain = handle.gain
                                if (gain < 1f) for (i in 0 until (n - 1) step 2) {
                                    val value = ((buffer[i].toInt() and 255) or (buffer[i+1].toInt() shl 8)).toShort().toInt()
                                    val scaled = (value * gain).toInt()
                                    buffer[i] = scaled.toByte()
                                    buffer[i+1] = (scaled shr 8).toByte()
                                }
                                line.write(buffer, 0, n)
                            }
                            check(decodedAudio || !isActive)
                        }
                    } while (isActive && handle.looping)
                    if (isActive) line.drain() else line.flush()
                }
            }
        } catch (cancel: CancellationException) { throw cancel }
          catch (_: Exception) { if (isActive) onFailure() }
    }
    return handle
}

private val workspaceEffectsScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
private var workspaceCueJob: Job? = null

internal actual fun playWorkspaceCue(cue: WorkspaceCue, level: Float, bank: String) {
    if (level <= 0f) return
    workspaceCueJob?.cancel()
    workspaceCueJob = workspaceEffectsScope.launch {
        runCatching {
            AudioSystem.getAudioInputStream(URI(wiiUAudioUri(cue.soundFile(bank))).toURL()).use { input ->
                val gain = level.coerceIn(0f, 1f)
                AudioSystem.getSourceDataLine(input.format).use { line ->
                    line.open(input.format)
                    line.start()
                    val bytes = ByteArray(2048)
                    while (isActive) {
                        val n = input.read(bytes)
                        if (n <= 0) break
                        if (gain < 1f) for (i in 0 until n - 1 step 2) {
                            val sample = ((bytes[i].toInt() and 255) or (bytes[i + 1].toInt() shl 8)).toShort()
                            val value = (sample * gain).toInt()
                            bytes[i] = value.toByte()
                            bytes[i + 1] = (value shr 8).toByte()
                        }
                        line.write(bytes, 0, n)
                    }
                    if (isActive) line.drain() else line.flush()
                }
            }
        }
    }
}
