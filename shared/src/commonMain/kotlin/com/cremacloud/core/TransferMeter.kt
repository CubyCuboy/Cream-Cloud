package com.cremacloud.core

import kotlin.time.TimeSource

data class TransferSample(val bytes: Long, val total: Long?, val bytesPerSecond: Long?, val reconnecting: Boolean = false) {
    val fraction: Float? get() = total?.takeIf { it > 0 }?.let { (bytes.toDouble() / it).coerceIn(0.0, 1.0).toFloat() }
}

internal class TransferMeter(private val elapsedMillis: () -> Long = monotonicClock()) {
    private var lastReport = -1L
    private var previousBytes = 0L

    /**
     * Reports the running average after 180 ms and throttles updates. Completion
     * means the bytes were read or written, not that the receiver confirmed them.
     */
    fun sample(bytes: Long, total: Long?, force: Boolean = false): TransferSample? {
        if (bytes < previousBytes) return null
        val now = elapsedMillis().coerceAtLeast(0L)
        if (!force && lastReport >= 0 && now - lastReport < 180L) return null
        lastReport = now
        previousBytes = bytes
        val knownTotal = total?.takeIf { it > 0 && it >= bytes }
        val rate = if (now >= 180 && bytes > 0) (bytes.toDouble() * 1000.0 / now).toLong().takeIf { it > 0 } else null
        return TransferSample(bytes, knownTotal, rate)
    }
}

private fun monotonicClock(): () -> Long {
    val start = TimeSource.Monotonic.markNow()
    return { start.elapsedNow().inWholeMilliseconds }
}

