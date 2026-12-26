package com.cremacloud.testtransfer

import android.graphics.ImageFormat
import android.media.Image
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaExtractor
import android.media.MediaFormat
import android.media.MediaMuxer
import com.cremacloud.core.CremaAndroidContext
import com.cremacloud.core.tr
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import java.io.File
import java.nio.ByteBuffer

private const val WAIT_US = 10_000L
private const val FRAME_US = 33_333L
private const val CODEC_TIMEOUT_MS = 30_000L

internal actual suspend fun canConvertWiiUVideo(): Boolean = withContext(Dispatchers.IO) {
    CremaAndroidContext.appContext() != null && runCatching {
        MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.any {
            it.isEncoder && it.supportedTypes.any { mime -> mime.equals(MediaFormat.MIMETYPE_VIDEO_AVC, true) } &&
                it.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC).colorFormats.contains(
                    MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible
                )
        }
    }.getOrDefault(false)
}

private fun MediaFormat.intOrNull(key: String): Int? =
    if (containsKey(key)) runCatching { getInteger(key) }.getOrNull() else null
private fun MediaFormat.longOrNull(key: String): Long? =
    if (containsKey(key)) runCatching { getLong(key) }.getOrNull() else null

/** Scale the cropped, flexible YUV420 planes respecting each row/pixel stride. */
private fun scaleFrame(source: Image, destination: Image) {
    check(source.format == ImageFormat.YUV_420_888 && destination.format == ImageFormat.YUV_420_888)
    val crop = source.cropRect
    val output = destination.cropRect
    for (plane in 0..2) {
        val divisor = if (plane == 0) 1 else 2
        val sw = (crop.width() + divisor - 1) / divisor
        val sh = (crop.height() + divisor - 1) / divisor
        val dw = output.width() / divisor
        val dh = output.height() / divisor
        check(sw > 0 && sh > 0 && dw > 0 && dh > 0)
        val src = source.planes[plane]
        val dst = destination.planes[plane]
        val sourceBytes = src.buffer.duplicate()
        val destBytes = dst.buffer.duplicate()
        val sx0 = crop.left / divisor
        val sy0 = crop.top / divisor
        val dx0 = output.left / divisor
        val dy0 = output.top / divisor
        val row = ByteArray(dw)
        for (y in 0 until dh) {
            val sy = sy0 + ((y.toLong() * sh) / dh).toInt()
            val si = sourceBytes.position() + sy * src.rowStride + sx0 * src.pixelStride
            val di = destBytes.position() + (dy0 + y) * dst.rowStride + dx0 * dst.pixelStride
            if (sw == dw && src.pixelStride == 1 && dst.pixelStride == 1) {
                val from = sourceBytes.duplicate()
                val to = destBytes.duplicate()
                from.position(si)
                from.get(row)
                to.position(di)
                to.put(row)
            } else {
                for (x in 0 until dw) {
                    val sx = ((x.toLong() * sw) / dw).toInt()
                    destBytes.put(di + x * dst.pixelStride, sourceBytes.get(si + sx * src.pixelStride))
                }
            }
        }
    }
}

private fun muxedVideoFormat(source: MediaFormat, size: WiiUVideoDimensions): MediaFormat =
    MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, size.width, size.height).apply {
        setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
        setInteger(MediaFormat.KEY_BIT_RATE, if (size.width.toLong() * size.height >= 700_000L) 2_500_000 else 1_300_000)
        setInteger(MediaFormat.KEY_FRAME_RATE, 30)
        setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
        // Retain source color description when present; flexible planes retain YUV channel order.
        for (key in listOf(MediaFormat.KEY_COLOR_STANDARD, MediaFormat.KEY_COLOR_RANGE, MediaFormat.KEY_COLOR_TRANSFER)) {
            source.intOrNull(key)?.let { setInteger(key, it) }
        }
    }

internal actual suspend fun convertWiiUVideo(file: PickedTestFile, onProgress: (Float?) -> Unit): PickedTestFile =
    withContext(Dispatchers.IO) {
        val context = CremaAndroidContext.appContext() ?: error(tr("wiiu_video_unavailable"))
        val dir = java.nio.file.Files.createTempDirectory(context.cacheDir.toPath(), "wiiu-video-").toFile()
        val source = File(dir, "source")
        val output = File(dir, "converted.mp4")
        try {
            source.writeBytes(file.bytes)
            onProgress(null)
            transcodeAndroid(source, output, onProgress)
            currentCoroutineContext().ensureActive()
            check(output.isFile && output.length() > 0) { tr("wiiu_video_convert_failed") }
            check(output.length() <= WIIU_COPY_MAX_BYTES) { tr("wiiu_video_too_large") }
            val bytes = output.readBytes()
            onProgress(1f)
            PickedTestFile(compatibleVideoFilename(file.filename), "video/mp4", bytes)
        } finally {
            source.delete()
            output.delete()
            dir.delete()
        }
    }

private suspend fun transcodeAndroid(source: File, output: File, onProgress: (Float?) -> Unit) {
    val video = MediaExtractor()
    val audio = MediaExtractor()
    var decoder: MediaCodec? = null
    var encoder: MediaCodec? = null
    var muxer: MediaMuxer? = null
    var muxStarted = false
    var completed = false
    val convertedAudio = File(output.parentFile, "audio-copy.m4a")
    try {
        video.setDataSource(source.absolutePath)
        val vi = (0 until video.trackCount).firstOrNull {
            video.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("video/") == true
        } ?: error(tr("wiiu_video_no_track"))
        val ai = (0 until video.trackCount).firstOrNull {
            video.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true
        }
        val videoFormat = video.getTrackFormat(vi)
        val mime = videoFormat.getString(MediaFormat.KEY_MIME) ?: error(tr("wiiu_video_no_track"))
        val duration = videoFormat.longOrNull(MediaFormat.KEY_DURATION)?.takeIf { it > 0 }
        val size = wiiUVideoDimensions(videoFormat.getInteger(MediaFormat.KEY_WIDTH), videoFormat.getInteger(MediaFormat.KEY_HEIGHT))
        // Remux AAC when safe; otherwise decode and encode supported stereo/mono audio first.
        // Never silently discard an existing audio track.
        var audioFormat = ai?.let { video.getTrackFormat(it) }
        var audioShare = 0f
        var audioPtsAdjustment = 0L
        if (audioFormat != null) {
            if (audioFormat.getString(MediaFormat.KEY_MIME) == MediaFormat.MIMETYPE_AUDIO_AAC &&
                (audioFormat.intOrNull(MediaFormat.KEY_CHANNEL_COUNT) ?: 0) in 1..2) {
                audio.setDataSource(source.absolutePath)
                audio.selectTrack(checkNotNull(ai))
            } else {
                audioShare = .15f
                val originalAudioStart = MediaExtractor().let { clock ->
                    try {
                        clock.setDataSource(source.absolutePath)
                        clock.selectTrack(checkNotNull(ai))
                        clock.sampleTime.coerceAtLeast(0L)
                    } finally { clock.release() }
                }
                encodeAudioAacForWiiU(source, checkNotNull(ai), convertedAudio) { progress ->
                    onProgress(progress?.times(audioShare))
                }
                audio.setDataSource(convertedAudio.absolutePath)
                audio.selectTrack(0)
                audioPtsAdjustment = originalAudioStart - audio.sampleTime.coerceAtLeast(0L)
                audioFormat = audio.getTrackFormat(0)
            }
        }
        video.selectTrack(vi)
        val sink = MediaMuxer(output.absolutePath, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4)
        muxer = sink
        videoFormat.intOrNull(MediaFormat.KEY_ROTATION)?.takeIf { it in setOf(0, 90, 180, 270) }?.let(sink::setOrientationHint)
        val audioTrack = audioFormat?.let(sink::addTrack)
        var videoTrack = -1
        val dec = MediaCodec.createDecoderByType(mime).also { decoder = it }
        videoFormat.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
        dec.configure(videoFormat, null, null, 0)
        dec.start()
        val enc = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC).also { encoder = it }
        enc.configure(muxedVideoFormat(videoFormat, size), null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        enc.start()
        val decoderInfo = MediaCodec.BufferInfo()
        val encoderInfo = MediaCodec.BufferInfo()
        var inputEnded = false
        var decoderEnded = false
        var encoderInputEnded = false
        var encoderEnded = false
        var firstPts = Long.MIN_VALUE
        var lastPts = Long.MIN_VALUE
        var emitted = 0
        var activity = System.currentTimeMillis()

        fun drainEncoder(wait: Long): Boolean {
            val index = enc.dequeueOutputBuffer(encoderInfo, wait)
            if (index == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                check(!muxStarted)
                videoTrack = sink.addTrack(enc.outputFormat)
                sink.start()
                muxStarted = true
                return true
            }
            if (index < 0) return false
            try {
                if (encoderInfo.size > 0 && encoderInfo.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0) {
                    check(muxStarted && videoTrack >= 0)
                    val buffer = enc.getOutputBuffer(index) ?: error(tr("wiiu_video_convert_failed"))
                    buffer.position(encoderInfo.offset)
                    buffer.limit(encoderInfo.offset + encoderInfo.size)
                    sink.writeSampleData(videoTrack, buffer, encoderInfo)
                    emitted++
                }
                if (encoderInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) encoderEnded = true
            } finally {
                enc.releaseOutputBuffer(index, false)
            }
            return true
        }

        suspend fun encoderInput(): Int {
            val started = System.currentTimeMillis()
            while (true) {
                currentCoroutineContext().ensureActive()
                while (drainEncoder(0)) {}
                val result = enc.dequeueInputBuffer(WAIT_US)
                if (result >= 0) return result
                check(System.currentTimeMillis() - started < CODEC_TIMEOUT_MS) { tr("wiiu_video_timeout") }
            }
        }

        while (!encoderEnded) {
            currentCoroutineContext().ensureActive()
            var advanced = false
            if (!inputEnded) {
                val i = dec.dequeueInputBuffer(0)
                if (i >= 0) {
                    val buffer = dec.getInputBuffer(i) ?: error(tr("wiiu_video_convert_failed"))
                    buffer.clear()
                    val bytes = video.readSampleData(buffer, 0)
                    if (bytes < 0) {
                        dec.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                        inputEnded = true
                    } else {
                        dec.queueInputBuffer(i, 0, bytes, video.sampleTime, 0)
                        video.advance()
                    }
                    advanced = true
                }
            }
            if (!decoderEnded) {
                val i = dec.dequeueOutputBuffer(decoderInfo, WAIT_US)
                if (i >= 0) {
                    try {
                        val pts = decoderInfo.presentationTimeUs
                        if (decoderInfo.size > 0 && decoderInfo.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0 &&
                            (lastPts == Long.MIN_VALUE || pts >= lastPts + FRAME_US - 1_000)) {
                            if (firstPts == Long.MIN_VALUE) firstPts = pts
                            val frame = dec.getOutputImage(i) ?: error(tr("wiiu_video_yuv_unsupported"))
                            val j = encoderInput()
                            val input = enc.getInputImage(j) ?: error(tr("wiiu_video_yuv_unsupported"))
                            try {
                                scaleFrame(frame, input)
                                enc.queueInputBuffer(j, 0, size.width * size.height * 3 / 2, (pts - firstPts).coerceAtLeast(0), 0)
                            } finally {
                                runCatching { frame.close() }
                            }
                            lastPts = pts
                            duration?.let {
                                val fraction = ((pts - firstPts).coerceAtLeast(0).toDouble() / it).toFloat().coerceIn(0f, 1f)
                                onProgress(audioShare + (.90f - audioShare) * fraction)
                            }
                        }
                        if (decoderInfo.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) decoderEnded = true
                    } finally {
                        dec.releaseOutputBuffer(i, false)
                    }
                    advanced = true
                } else if (i == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) advanced = true
            }
            if (decoderEnded && !encoderInputEnded) {
                val i = encoderInput()
                enc.queueInputBuffer(i, 0, 0,
                    if (firstPts == Long.MIN_VALUE) 0 else (lastPts - firstPts).coerceAtLeast(0) + FRAME_US,
                    MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                encoderInputEnded = true
                advanced = true
            }
            if (drainEncoder(if (!advanced) WAIT_US else 0L)) advanced = true
            if (advanced) activity = System.currentTimeMillis()
            check(System.currentTimeMillis() - activity < CODEC_TIMEOUT_MS) { tr("wiiu_video_timeout") }
            check(output.length() <= WIIU_COPY_MAX_BYTES) { tr("wiiu_video_too_large") }
        }

        check(muxStarted && emitted > 0) { tr("wiiu_video_convert_failed") }
        if (audioTrack != null) {
            onProgress(.9f)
            val maxInput = (audioFormat?.intOrNull(MediaFormat.KEY_MAX_INPUT_SIZE) ?: 64 * 1024).coerceIn(64 * 1024, 2 * 1024 * 1024)
            val buffer = ByteBuffer.allocate(maxInput)
            val info = MediaCodec.BufferInfo()
            while (true) {
                currentCoroutineContext().ensureActive()
                buffer.clear()
                val count = audio.readSampleData(buffer, 0)
                if (count < 0) break
                val pts = audio.sampleTime + audioPtsAdjustment - firstPts
                if (pts >= 0) {
                    info.set(0, count, pts, if (audio.sampleFlags and MediaExtractor.SAMPLE_FLAG_SYNC != 0) MediaCodec.BUFFER_FLAG_KEY_FRAME else 0)
                    buffer.position(0)
                    buffer.limit(count)
                    sink.writeSampleData(audioTrack, buffer, info)
                }
                duration?.let { onProgress((.9f + .09f * (pts.toDouble() / it).toFloat().coerceIn(0f, 1f))) }
                audio.advance()
                check(output.length() <= WIIU_COPY_MAX_BYTES) { tr("wiiu_video_too_large") }
            }
        }
        sink.stop()
        muxStarted = false
        completed = true
    } finally {
        decoder?.let { runCatching { it.stop() }; it.release() }
        encoder?.let { runCatching { it.stop() }; it.release() }
        video.release()
        audio.release()
        if (muxStarted) runCatching { muxer?.stop() }
        muxer?.release()
        if (!completed) output.delete()
        convertedAudio.delete()
    }
}
