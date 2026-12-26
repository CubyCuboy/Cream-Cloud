package com.cremacloud.core

import java.io.File
import java.nio.file.Files
import java.nio.file.LinkOption
import java.util.concurrent.TimeUnit

/** Only disposable, app-generated cover staging files; never touch media,
 * saves, transaction journals, partial downloads or resume spools.
 * One bounded pass per known cache directory, under the existing IO/lock. */
internal object OwnedCacheMaintenance {
    private val visited = LinkedHashSet<String>()
    private val scratchName = Regex("(cover|active)-[0-9]+\\.tmp")
    private val age = TimeUnit.DAYS.toMillis(1)

    @Synchronized
    fun once(directory: File) {
        if (!directory.isDirectory) return
        val path = directory.absoluteFile.toPath().normalize().toString()
        if (!visited.add(path)) return
        if (visited.size > 128) visited.remove(visited.first())
        sweep(directory)
    }

    internal fun sweep(directory: File, now: Long = System.currentTimeMillis()): Int {
        val root = directory.absoluteFile.toPath().normalize()
        if (!Files.isDirectory(root, LinkOption.NOFOLLOW_LINKS) || now <= age) return 0
        return runCatching {
            Files.newDirectoryStream(root).use { stream ->
                var removed = 0
                stream.asSequence().take(4096).forEach { file ->
                    if (file.parent == root && scratchName.matches(file.fileName.toString()) &&
                        Files.isRegularFile(file, LinkOption.NOFOLLOW_LINKS)) {
                        val updated = runCatching {
                            Files.getLastModifiedTime(file, LinkOption.NOFOLLOW_LINKS).toMillis()
                        }.getOrNull()
                        if (updated != null && updated > 0 && updated <= now - age &&
                            runCatching { Files.deleteIfExists(file) }.getOrDefault(false)) removed++
                    }
                }
                removed
            }
        }.getOrDefault(0)
    }
}
