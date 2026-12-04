package com.cremacloud.core

import java.io.File

private fun variantRoot(consoleDir: File) = consoleDir.resolve("variants")

private fun variantDir(consoleDir: File, titleId: String) =
    variantRoot(consoleDir).resolve(titleId.trim().uppercase())

internal fun fetchCoverBatch(
    consoleDir: File,
    title: GameTitle,
    onProgress: (CoverBatchProgress) -> Unit,
    fetch: (String) -> GameTdbArt.Response = { GameTdbArt.fetch(it) }
): CoverBatchResult {
    val titleId = title.titleId.trim()
    if (!isValidBatchTitleId(titleId)) {
        return CoverBatchResult(0, "Introduce un código de juego válido.")
    }

    val groups = GameTdbArt.batchCandidateUrls(title.system, titleId).groupBy { url ->
        val parts = url.split('/')
        parts[4] to parts[5]
    }
    if (groups.isEmpty()) return CoverBatchResult(0, "Introduce un código de juego válido.")

    val dir = variantDir(consoleDir, titleId)
    val existing = readVariants(dir).associateBy { it.type to it.region }
    var saved = 0
    var checked = 0
    onProgress(CoverBatchProgress(checked, groups.size, saved))
    for ((variant, urls) in groups) {
        if (variant !in existing) {
            val (type, region) = variant
            for (url in urls) {
                val response = fetch(url)
                val bytes = response.bytes
                when {
                    response.status == -1 ->
                        return CoverBatchResult(saved, "Se interrumpió la conexión con GameTDB.")
                    response.status == 403 || response.status == 429 || response.status >= 500 ->
                        return CoverBatchResult(saved, "GameTDB respondió HTTP ${response.status}. Puedes reintentar el lote.")
                    response.status in 200..299 && bytes != null -> {
                        val extension = imageExtension(bytes) ?: continue
                        val written = runCatching {
                            writeCoverVariant(dir, title.name, CoverOption(type, region), extension, bytes)
                        }.isSuccess
                        if (!written) return CoverBatchResult(saved, "No se pudo guardar la variante $type · $region.")
                        saved++
                        break
                    }
                }
            }
        }
        checked++
        onProgress(CoverBatchProgress(checked, groups.size, saved))
    }

    return when {
        saved > 0 || existing.isNotEmpty() -> CoverBatchResult(saved)
        else -> CoverBatchResult(0, "GameTDB no tiene carátulas para este código.")
    }
}

private fun imageExtension(bytes: ByteArray): String? {
    val png = byteArrayOf(0x89.toByte(), 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a)
    if (bytes.size >= png.size && png.indices.all { bytes[it] == png[it] }) return "png"
    val jpeg = byteArrayOf(0xff.toByte(), 0xd8.toByte(), 0xff.toByte())
    if (bytes.size >= jpeg.size && jpeg.indices.all { bytes[it] == jpeg[it] }) return "jpg"
    return null
}

private fun readVariants(dir: File): List<CoverVariant> =
    dir.listFiles().orEmpty().mapNotNull { file ->
        if (!file.isFile || file.extension !in setOf("png", "jpg")) return@mapNotNull null
        val parts = file.nameWithoutExtension.split('-', limit = 2)
        if (parts.size != 2) return@mapNotNull null
        CoverVariant(parts[0], parts[1], file.absolutePath, file.length().coerceAtMost(Int.MAX_VALUE.toLong()).toInt())
    }.sortedWith(compareBy(CoverVariant::type, CoverVariant::region))

internal fun mergeCoverVariants(root: File, primary: List<DownloadedCover>): List<DownloadedCover> {
    val covers = primary.associateBy { it.system to it.titleId.uppercase() }.toMutableMap()
    for (system in GameSystem.entries) {
        val consoleDir = root.resolve(system.key)
        for (dir in variantRoot(consoleDir).listFiles().orEmpty()) {
            val variants = readVariants(dir)
            val first = variants.firstOrNull() ?: continue
            val key = system to dir.name.uppercase()
            val existing = covers[key]
            val pinnedName = runCatching { dir.resolve("active.txt").readText() }.getOrNull()
            val pinned = variants.firstOrNull { File(it.path).name == pinnedName }
            val original = existing ?: run {
                val title = runCatching { dir.resolve("title.txt").readText() }.getOrNull()
                val iconFile = consoleDir.resolve("${dir.name.uppercase()}_icon.png")
                val iconPath = if (iconFile.isFile) iconFile.absolutePath else null
                DownloadedCover(dir.name, title, system, first.path, first.bytes, iconPath = iconPath)
            }
            covers[key] = original.copy(
                path = pinned?.path ?: original.path,
                bytes = pinned?.bytes ?: original.bytes,
                variants = variants,
                pinnedVariantPath = pinned?.path
            )
        }
    }
    return covers.values.sortedBy { (it.name ?: it.titleId).lowercase() }
}


internal fun pinCoverVariant(consoleDir: File, titleId: String, variantPath: String?): Boolean {
    if (!isValidBatchTitleId(titleId)) return false
    val dir = variantDir(consoleDir, titleId)
    val marker = dir.resolve("active.txt")
    if (variantPath == null) return !marker.exists() || marker.delete()
    val variant = readVariants(dir).firstOrNull { it.path == variantPath } ?: return false
    return runCatching {
        val temp = File.createTempFile("active-", ".tmp", dir)
        try {
            temp.writeText(File(variant.path).name)
            java.nio.file.Files.move(
                temp.toPath(), marker.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING
            )
        } finally {
            temp.delete()
        }
    }.isSuccess
}

internal fun discoverCoverAlternatives(title: GameTitle, saved: Set<CoverOption>): Sequence<RemoteCoverOption> =
    sequence {
        if (!isValidBatchTitleId(title.titleId)) return@sequence
        val groups = GameTdbArt.batchCandidateUrls(title.system, title.titleId).groupBy { url ->
            val parts = url.split('/')
            CoverOption(parts[4], parts[5])
        }
        for ((option, urls) in groups) {
            if (option in saved) continue
            for (url in urls) {
                if (Thread.currentThread().isInterrupted) return@sequence
                val response = GameTdbArt.fetch(url, timeoutMs = 2500)
                val bytes = response.bytes
                if (response.status == -1 || response.status == 403 || response.status == 429 || response.status >= 500) {
                    throw java.io.IOException("No se pudieron buscar todas las alternativas en GameTDB.")
                }
                if (response.status in 200..299 && bytes != null && imageExtension(bytes) != null) {
                    yield(RemoteCoverOption(option, url))
                    break
                }
            }
        }
    }

internal fun saveCoverAlternative(consoleDir: File, title: GameTitle, remote: RemoteCoverOption): String? {
    if (!isValidBatchTitleId(title.titleId)) return "El código del juego no es válido."
    val option = remote.option
    val dir = variantDir(consoleDir, title.titleId)
    if (readVariants(dir).any { it.type == option.type && it.region == option.region }) return null
    val response = GameTdbArt.fetch(remote.url)
    val bytes = response.bytes
    val extension = bytes?.let(::imageExtension)
    if (response.status !in 200..299 || bytes == null || extension == null) {
        return "No se pudo descargar esta alternativa. Inténtalo de nuevo."
    }
    return runCatching {
        writeCoverVariant(dir, title.name, option, extension, bytes)
    }.fold({ null }, { "No se pudo guardar esta alternativa." })
}

private fun writeCoverVariant(dir: File, name: String, option: CoverOption, extension: String, bytes: ByteArray) {
    check(dir.isDirectory || dir.mkdirs())
    dir.resolve("title.txt").writeText(name)
    val temp = File.createTempFile("cover-", ".tmp", dir)
    try {
        temp.writeBytes(bytes)
        check(temp.renameTo(dir.resolve("${option.type}-${option.region}.$extension")))
    } finally {
        temp.delete()
    }
}

private fun isValidBatchTitleId(titleId: String): Boolean =
    GameTdbArt.isValidTitleId(titleId) && titleId.trim() !in setOf(".", "..")

internal fun deleteCoverVariants(consoleDir: File, titleId: String): Boolean {
    if (!isValidBatchTitleId(titleId)) return false
    val dir = variantDir(consoleDir, titleId)
    return dir.isDirectory && dir.deleteRecursively()
}

internal fun deleteConsoleCoverVariants(consoleDir: File): Int {
    return variantRoot(consoleDir).listFiles().orEmpty().count { it.isDirectory && it.deleteRecursively() }
}
