package com.cremacloud.core

import android.media.MediaPlayer
import android.media.AudioAttributes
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

internal actual fun startWorkspaceMusic(
    track: WorkspaceMusicTrack, level: Float, onFailure: () -> Unit
): WorkspaceMusicPlayback {
    val player = MediaPlayer()
    var closed = false
    var loop = true
    var prepared = false
    val mixGain = if (isBundledWorkspaceTrack(track)) wiiUMusicMixGain else 1f
    var gain = level.coerceIn(0f, 1f) * mixGain
    val handle = object : WorkspaceMusicPlayback {
        override fun setVolume(level: Float) {
            gain = level.coerceIn(0f, 1f) * mixGain
            if (!closed) runCatching { player.setVolume(gain, gain) }
        }
        override fun setLoop(enabled: Boolean) {
            loop = enabled
            if (prepared && !closed) runCatching { player.isLooping = enabled }
        }
        override fun close() { if (!closed) { closed = true; player.release() } }
    }
    runCatching {
        val ctx = checkNotNull(CremaAndroidContext.appContext())
        val uri = Uri.parse(track.location)
        val bundled = isBundledWorkspaceTrack(track)
        if (!bundled) check(uri.scheme == "content" &&
            ctx.contentResolver.persistedUriPermissions.any { it.uri == uri && it.isReadPermission })
        player.setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
        if (bundled) androidWiiUAudioSource(player, checkNotNull(bundledMusicAsset(track))) else player.setDataSource(ctx, uri)
        player.setOnPreparedListener {
            if (!closed) runCatching { prepared = true; it.isLooping = loop; it.setVolume(gain, gain); it.start() }
                .onFailure { handle.close(); onFailure() }
        }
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
