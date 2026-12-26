package com.cremacloud.core

import android.media.MediaPlayer
import android.media.AudioAttributes
import android.media.AudioManager
import android.media.AudioFocusRequest
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.net.Uri
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume

object WorkspaceAudioPicker {
    @Volatile private var launcher: ((((WorkspaceMusicTrack?) -> Unit)) -> Unit)? = null

    fun register(value: ((WorkspaceMusicTrack?) -> Unit) -> Unit) { launcher = value }

    internal suspend fun pick(): WorkspaceMusicTrack? = suspendCancellableCoroutine { continuation ->
        val action = launcher
        if (action == null) continuation.resume(null)
        else action { if (continuation.isActive) continuation.resume(it) }
    }
}

internal actual suspend fun pickWorkspaceMusic(): WorkspaceMusicTrack? = WorkspaceAudioPicker.pick()

/** MainActivity owns foreground state even while launching an external picker.
 * Focus requests are scoped to the current music player and abandoned on pause. */
object WorkspaceAudioLifecycle {
    private var foreground = false
    private var onVisibility: ((Boolean) -> Unit)? = null
    fun foregroundChanged(active: Boolean) {
        if (foreground == active) return
        foreground = active
        onVisibility?.invoke(active)
    }
    internal fun attach(callback: (Boolean) -> Unit) {
        onVisibility = callback
        callback(foreground)
    }
    internal fun detach(callback: (Boolean) -> Unit) {
        if (onVisibility === callback) onVisibility = null
    }
}

internal actual fun startWorkspaceMusic(
    track: WorkspaceMusicTrack, level: Float, onFailure: () -> Unit
): WorkspaceMusicPlayback {
    val ctx = CremaAndroidContext.appContext() ?: return object : WorkspaceMusicPlayback {
        init { onFailure() }
        override fun setVolume(level: Float) {}
        override fun setLoop(enabled: Boolean) {}
        override fun close() {}
    }
    val manager = ctx.getSystemService(android.content.Context.AUDIO_SERVICE) as AudioManager
    val main = Handler(Looper.getMainLooper())
    val attrs = AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build()
    val player = MediaPlayer()
    val gate = MusicFocusGate()
    var closed = false
    var loop = true
    var hasFocusRequest = false
    var ended = false
    val mixGain = if (isBundledWorkspaceTrack(track)) wiiUMusicMixGain else 1f
    var gain = level.coerceIn(0f, 1f) * mixGain
    gate.enabled = gain > 0f
    fun synchronize() {
        if (closed || !gate.prepared) return
        runCatching {
            if (gate.shouldPlay && !ended) {
                player.setVolume(gain, gain)
                if (!player.isPlaying) player.start()
            } else {
                player.setVolume(0f, 0f)
                if (player.isPlaying) player.pause()
            }
        }
    }
    val listener = AudioManager.OnAudioFocusChangeListener { focus ->
        // Legacy listeners may run off the UI thread. Ignore stale callbacks
        // after abandoning the request or releasing this player.
        main.post {
            if (!closed && hasFocusRequest) {
                gate.focused = focus == AudioManager.AUDIOFOCUS_GAIN
                synchronize()
            }
        }
    }
    val request = if (Build.VERSION.SDK_INT >= 26) AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
        .setAudioAttributes(attrs)
        .setAcceptsDelayedFocusGain(true)
        .setWillPauseWhenDucked(true)
        .setOnAudioFocusChangeListener(listener, main)
        .build() else null
    @Suppress("DEPRECATION")
    fun releaseFocus() {
        if (hasFocusRequest) {
            hasFocusRequest = false
            if (Build.VERSION.SDK_INT >= 26 && request != null) manager.abandonAudioFocusRequest(request)
            else manager.abandonAudioFocus(listener)
        }
        gate.focused = false
    }
    @Suppress("DEPRECATION")
    fun requestFocusIfNeeded() {
        if (!gate.foreground || !gate.enabled || !gate.prepared || closed || ended || hasFocusRequest) return
        hasFocusRequest = true
        val result = if (Build.VERSION.SDK_INT >= 26 && request != null) manager.requestAudioFocus(request)
            else manager.requestAudioFocus(listener, AudioManager.STREAM_MUSIC, AudioManager.AUDIOFOCUS_GAIN)
        gate.focused = result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED
        if (result == AudioManager.AUDIOFOCUS_REQUEST_FAILED) hasFocusRequest = false
    }
    val visibility: (Boolean) -> Unit = { active ->
        gate.foreground = active
        if (active) requestFocusIfNeeded() else releaseFocus()
        synchronize()
    }
    val handle = object : WorkspaceMusicPlayback {
        override fun setVolume(level: Float) {
            val previous = gate.enabled
            gain = level.coerceIn(0f, 1f) * mixGain
            gate.enabled = gain > 0f
            if (previous && !gate.enabled) releaseFocus()
            else if (!previous && gate.enabled) requestFocusIfNeeded()
            synchronize()
        }
        override fun setLoop(enabled: Boolean) {
            loop = enabled
            if (gate.prepared && !closed) runCatching { player.isLooping = enabled }
        }
        override fun close() {
            if (!closed) {
                closed = true
                WorkspaceAudioLifecycle.detach(visibility)
                releaseFocus()
                player.release()
            }
        }
    }
    runCatching {
        val uri = Uri.parse(track.location)
        val bundled = isBundledWorkspaceTrack(track)
        if (!bundled) check(uri.scheme == "content" &&
            ctx.contentResolver.persistedUriPermissions.any { it.uri == uri && it.isReadPermission })
        player.setAudioAttributes(attrs)
        if (bundled) androidWiiUAudioSource(player, checkNotNull(bundledMusicAsset(track))) else player.setDataSource(ctx, uri)
        WorkspaceAudioLifecycle.attach(visibility)
        player.setOnPreparedListener {
            if (!closed) runCatching {
                gate.prepared = true
                it.isLooping = loop
                requestFocusIfNeeded()
                synchronize()
            }.onFailure { handle.close(); onFailure() }
        }
        player.setOnCompletionListener { ended = true; releaseFocus() }
        player.setOnErrorListener { _, _, _ -> handle.close(); onFailure(); true }
        player.prepareAsync()
    }.onFailure { handle.close(); onFailure() }
    return handle
}

private fun androidWiiUAudioSource(player: MediaPlayer, file: String) {
    val context = checkNotNull(CremaAndroidContext.appContext())
    val uri = Uri.parse(wiiUAudioUri(file))
    val path = checkNotNull(uri.path).removePrefix("/android_asset/")
    check(path.startsWith("composeResources/"))
    context.assets.openFd(path).use { asset ->
        player.setDataSource(asset.fileDescriptor, asset.startOffset, asset.length)
    }
}

private var workspaceEffect: MediaPlayer? = null

internal actual fun playWorkspaceCue(cue: WorkspaceCue, level: Float, bank: String) {
    if (level <= 0f) return
    val gain = level.coerceIn(0f, 1f)
    val previous = workspaceEffect
    workspaceEffect = null
    previous?.release()
    val player = MediaPlayer()
    workspaceEffect = player
    fun finished() {
        if (workspaceEffect !== player) return
        workspaceEffect = null
        player.release()
    }
    runCatching {
        player.setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
        androidWiiUAudioSource(player, cue.soundFile(bank))
        player.setOnPreparedListener {
            if (workspaceEffect === player) runCatching {
                it.setVolume(gain, gain)
                it.start()
            }.onFailure { finished() }
        }
        player.setOnCompletionListener { finished() }
        player.setOnErrorListener { _, _, _ -> finished(); true }
        player.prepareAsync()
    }.onFailure { finished() }
}
