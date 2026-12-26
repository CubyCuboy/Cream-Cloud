package com.cremacloud.core

import java.io.File
import java.security.MessageDigest
import java.util.concurrent.TimeUnit

private const val MAX_THUMBNAIL_BYTES = 6L * 1024 * 1024
private const val MAX_THUMBNAIL_CACHE_BYTES = 64L * 1024 * 1024
private const val MAX_THUMBNAIL_COUNT = 512
private val thumbnailMaxAge = TimeUnit.DAYS.toMillis(30)
private val thumbnailCacheLock = Any()
private var thumbnailCacheGeneration = 0L

internal fun coverThumbnailCacheStats(directory: File?): CoverPreviewStorage = synchronized(thumbnailCacheLock) {
    val files = thumbnailCacheFiles(directory)
    CoverPreviewStorage(files.size, files.sumOf(File::length))
}

internal fun coverThumbnailCacheBytes(directory: File?): Long = coverThumbnailCacheStats(directory).bytes

internal fun clearCoverThumbnailCache(directory: File?): Long = synchronized(thumbnailCacheLock) {
    thumbnailCacheGeneration++
    val files = thumbnailCacheFiles(directory)
    files.forEach { it.delete() }
    files.filter(File::exists).sumOf(File::length)
}

private fun thumbnailCacheFiles(directory: File?): List<File> {
    if (directory == null || !directory.exists()) return emptyList()
    return checkNotNull(directory.listFiles()) { tr("core_cover_cache_read") }
        .filter { it.isFile && it.extension == "cover" }
}

internal fun <T : Any> loadCachedCoverThumbnail(
    directory: File?,
    key: String,
    decode: (ByteArray) -> T?,
    fetch: () -> ByteArray?
): T? {
    val generation = synchronized(thumbnailCacheLock) {
        directory?.let(OwnedCacheMaintenance::once)
        thumbnailCacheGeneration
    }
    val filename = MessageDigest.getInstance("SHA-256").digest(key.encodeToByteArray())
        .joinToString("") { it.toUByte().toString(16).padStart(2, '0') } + ".cover"
    val file = directory?.resolve(filename)
    val now = System.currentTimeMillis()

    if (file != null) {
        val fromDisk = runCatching {
            if (!file.isFile || file.length() !in 1..MAX_THUMBNAIL_BYTES ||
                now - file.lastModified() >= thumbnailMaxAge
            ) null else decode(file.readBytes())
        }.getOrNull()
        if (fromDisk != null) return fromDisk
    }

    val bytes = fetch()?.takeIf { it.isNotEmpty() && it.size <= MAX_THUMBNAIL_BYTES } ?: return null
    val preview = decode(bytes) ?: return null
    if (file != null) {
        synchronized(thumbnailCacheLock) {
            if (generation != thumbnailCacheGeneration) return preview
            runCatching {
                val parent = file.parentFile ?: return@runCatching
                if (parent.isDirectory || parent.mkdirs()) {
                    val temp = File.createTempFile("cover-", ".tmp", parent)
                    try {
                        temp.writeBytes(bytes)
                        java.nio.file.Files.move(temp.toPath(), file.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING)
                    } finally {
                        temp.delete()
                    }
                    trimCoverThumbnailCache(parent)
                }
            }
        }
    }
    return preview
}

private fun trimCoverThumbnailCache(directory: File) {
    val newest = thumbnailCacheFiles(directory).sortedByDescending(File::lastModified)
    var retained = 0L
    newest.forEachIndexed { index, file ->
        retained += file.length()
        if (index >= MAX_THUMBNAIL_COUNT || retained > MAX_THUMBNAIL_CACHE_BYTES) file.delete()
    }
}
