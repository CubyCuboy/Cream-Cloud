package com.cremacloud.testtransfer

import android.media.AudioFormat
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaExtractor
import android.media.MediaFormat
import android.media.MediaMuxer
import com.cremacloud.core.tr
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import java.io.File

/** Audio-only conversion, with a separate muxer so the video pipeline never waits on audio format negotiation. */
internal suspend fun encodeAudioAacForWiiU(source: File, track: Int, output: File, progress: (Float?) -> Unit) {
    val extractor = MediaExtractor()
    var decoder: MediaCodec? = null
    var encoder: MediaCodec? = null
    var muxer: MediaMuxer? = null
    var muxStarted = false
    var complete = false
    try {
        extractor.setDataSource(source.absolutePath)
        extractor.selectTrack(track)
        val sourceFormat = extractor.getTrackFormat(track)
        val duration = runCatching { sourceFormat.getLong(MediaFormat.KEY_DURATION) }.getOrNull()?.takeIf { it > 0 }
        val mime = sourceFormat.getString(MediaFormat.KEY_MIME) ?: error(tr("wiiu_video_audio_unsupported"))
        val dec = MediaCodec.createDecoderByType(mime).also { decoder = it }
        dec.configure(sourceFormat, null, null, 0)
        dec.start()
        val sink = MediaMuxer(output.absolutePath, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4).also { muxer = it }
        val decoded = MediaCodec.BufferInfo()
        val encoded = MediaCodec.BufferInfo()
        var channels = 0
        var sampleRate = 0
        var firstPts = Long.MIN_VALUE
        var lastPts = 0L
        var inputEnded = false
        var decodeEnded = false
        var encoderEos = false
        var encodeEnded = false
        var outTrack = -1
        var packets = 0
        var deadline = System.currentTimeMillis() + 30_000L

        fun setup(format: MediaFormat) {
            check(encoder == null) { tr("wiiu_video_audio_unsupported") }
            channels = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            sampleRate = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            val pcm = runCatching { format.getInteger(MediaFormat.KEY_PCM_ENCODING) }.getOrDefault(AudioFormat.ENCODING_PCM_16BIT)
            // No false success: do not drop multichannel audio or reinterpret float PCM as 16-bit samples.
            check(channels in 1..2 && pcm == AudioFormat.ENCODING_PCM_16BIT && sampleRate in 8000..48000) {
                tr("wiiu_video_audio_unsupported")
            }
            val target = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, sampleRate, channels).apply {
                setInteger(MediaFormat.KEY_AAC_PROFILE, MediaCodecInfo.CodecProfileLevel.AACObjectLC)
                setInteger(MediaFormat.KEY_BIT_RATE, if (channels == 1) 96_000 else 128_000)
                setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 16 * 1024)
            }
            encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC)
            encoder!!.configure(target, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
            encoder!!.start()
        }

        fun drain(wait: Long): Boolean {
            val enc = encoder ?: return false
            val index = enc.dequeueOutputBuffer(encoded, wait)
            if (index == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                check(!muxStarted)
                outTrack = sink.addTrack(enc.outputFormat)
                sink.start()
                muxStarted = true
                return true
            }
            if (index < 0) return false
            try {
                if (encoded.size > 0 && encoded.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0) {
                    check(muxStarted)
                    val buffer = enc.getOutputBuffer(index) ?: error(tr("wiiu_video_convert_failed"))
                    buffer.position(encoded.offset)
                    buffer.limit(encoded.offset + encoded.size)
                    sink.writeSampleData(outTrack, buffer, encoded)
                    packets++
                }
                if (encoded.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) encodeEnded = true
            } finally {
                enc.releaseOutputBuffer(index, false)
            }
            return true
        }

        suspend fun waitInput(): Int {
            val enc = checkNotNull(encoder)
            val until = System.currentTimeMillis() + 30_000L
            while (true) {
                currentCoroutineContext().ensureActive()
                while (drain(0L)) {}
                val index = enc.dequeueInputBuffer(10000L)
                if (index >= 0) return index
                check(System.currentTimeMillis() < until) { tr("wiiu_video_timeout") }
            }
        }

        while (!encodeEnded) {
            currentCoroutineContext().ensureActive()
            var advanced = false
            if (!inputEnded) {
                val index = dec.dequeueInputBuffer(0L)
                if (index >= 0) {
                    val buffer = dec.getInputBuffer(index) ?: error(tr("wiiu_video_convert_failed"))
                    buffer.clear()
                    val count = extractor.readSampleData(buffer, 0)
                    if (count < 0) {
                        dec.queueInputBuffer(index, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                        inputEnded = true
                    } else {
                        dec.queueInputBuffer(index, 0, count, extractor.sampleTime, 0)
                        extractor.advance()
                    }
                    advanced = true
                }
            }

            if (!decodeEnded) {
                val index = dec.dequeueOutputBuffer(decoded, 10000L)
                when {
                    index == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                        setup(dec.outputFormat)
                        advanced = true
                    }
                    index >= 0 -> {
                        try {
                            if (decoded.size > 0 && decoded.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0) {
                                if (encoder == null) setup(dec.outputFormat)
                                val enc = checkNotNull(encoder)
                                val pcm = dec.getOutputBuffer(index) ?: error(tr("wiiu_video_convert_failed"))
                                pcm.position(decoded.offset)
                                pcm.limit(decoded.offset + decoded.size)
                                val frameBytes = channels * 2
                                check(pcm.remaining() % frameBytes == 0) { tr("wiiu_video_audio_unsupported") }
                                if (firstPts == Long.MIN_VALUE) firstPts = decoded.presentationTimeUs
                                var framesSent = 0L
                                val pts = decoded.presentationTimeUs
                                while (pcm.hasRemaining()) {
                                    val inputIndex = waitInput()
                                    val input = enc.getInputBuffer(inputIndex) ?: error(tr("wiiu_video_convert_failed"))
                                    input.clear()
                                    val count = minOf(pcm.remaining(), input.remaining()) / frameBytes * frameBytes
                                    check(count > 0)
                                    val slice = pcm.duplicate()
                                    slice.limit(pcm.position() + count)
                                    input.put(slice)
                                    pcm.position(pcm.position() + count)
                                    val samplePts = (pts + framesSent * 1_000_000L / sampleRate).coerceAtLeast(0L)
                                    enc.queueInputBuffer(inputIndex, 0, count, samplePts, 0)
                                    framesSent += count / frameBytes
                                    lastPts = samplePts + count.toLong() * 1_000_000L / frameBytes / sampleRate
                                }
                                duration?.let { progress(((pts - firstPts).coerceAtLeast(0L).toDouble() / it).toFloat().coerceIn(0f, .99f)) }
                            }
                            if (decoded.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) decodeEnded = true
                        } finally {
                            dec.releaseOutputBuffer(index, false)
                        }
                        advanced = true
                    }
                }
            }
            if (decodeEnded && !encoderEos) {
                val inputIndex = waitInput()
                checkNotNull(encoder).queueInputBuffer(inputIndex, 0, 0, lastPts, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                encoderEos = true
                advanced = true
            }
            if (drain(if (advanced) 0L else 10_000L)) advanced = true
            if (advanced) deadline = System.currentTimeMillis() + 30_000L
            check(System.currentTimeMillis() < deadline) { tr("wiiu_video_timeout") }
            check(output.length() <= WIIU_COPY_MAX_BYTES) { tr("wiiu_video_too_large") }
        }

        check(muxStarted && packets > 0) { tr("wiiu_video_audio_unsupported") }
        sink.stop()
        muxStarted = false
        complete = true
        progress(1f)
    } finally {
        decoder?.let { runCatching { it.stop() }; runCatching { it.release() } }
        encoder?.let { runCatching { it.stop() }; runCatching { it.release() } }
        extractor.release()
        if (muxStarted) runCatching { muxer?.stop() }
        runCatching { muxer?.release() }
        if (!complete) output.delete()
    }
}
