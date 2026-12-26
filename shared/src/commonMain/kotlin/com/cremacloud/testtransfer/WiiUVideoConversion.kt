package com.cremacloud.testtransfer

/** This is a new, temporary copy. Never writes to the user's source. */
internal const val WIIU_COPY_MAX_BYTES = 50L * 1024 * 1024
internal enum class WiiUConversionChoice { ORIGINAL, COMPATIBLE, CANCEL }
internal data class WiiUConversionPrompt(
    val filename: String,
    val available: Boolean,
    val progress: Float? = null,
    val converting: Boolean = false
)

internal fun isConvertibleVideo(file: PickedTestFile): Boolean =
    file.mimeType.startsWith("video/", ignoreCase = true) ||
        file.filename.substringAfterLast('.', "").lowercase() in
        setOf("mp4", "mkv", "mov", "avi", "webm", "m4v", "3gp", "mpeg", "mpg", "ts", "wmv")

internal fun compatibleVideoFilename(name: String): String =
    name.substringBeforeLast('.', name).replace(Regex("[\\\\/:*?\"<>|]"), "_").take(100) + " - Wii U.mp4"

internal data class WiiUVideoDimensions(val width: Int, val height: Int)
internal fun wiiUVideoDimensions(width: Int, height: Int): WiiUVideoDimensions {
    require(width > 0 && height > 0)
    val portrait = height > width
    val maxW = if (portrait) 720 else 1280
    val maxH = if (portrait) 1280 else 720
    val scale = minOf(1.0, maxW.toDouble() / width, maxH.toDouble() / height)
    fun dimension(n: Int) = ((n * scale).toInt() / 2 * 2).coerceAtLeast(2)
    return WiiUVideoDimensions(dimension(width), dimension(height))
}

internal expect suspend fun canConvertWiiUVideo(): Boolean
internal expect suspend fun convertWiiUVideo(file: PickedTestFile, onProgress: (Float?) -> Unit): PickedTestFile
