package com.cremacloud.core

import android.content.ContentValues
import android.graphics.BitmapFactory
import android.os.Build
import android.os.Environment
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.cremacloud.network.NetworkHelpers
import java.io.File

actual fun downloadGameCover(
    system: GameSystem,
    titleId: String,
    name: String?
): CoverDownloadResult {
    val ctx = CremaAndroidContext.appContext()
        ?: return CoverDownloadResult(false, "La app aún no está inicializada.")
    val tid = titleId.trim()
    if (!GameTdbArt.isValidTitleId(tid)) {
        return CoverDownloadResult(false, "Código inválido: \"$titleId\".")
    }

    val resp = GameTdbArt.fetchCover(system, tid)
    val url = resp.finalUrl ?: GameTdbArt.buildCandidateUrls(system, tid).firstOrNull() ?: ""
    when {
        resp.status == -1 ->
            return CoverDownloadResult(false, "Error de red al contactar GameTDB. Revisa tu conexión.")
        resp.status == 404 ->
            return CoverDownloadResult(false, "No se encontró carátula para $tid (${system.labelEs}). Verifica el código.")
        resp.status !in 200..299 ->
            return CoverDownloadResult(false, "GameTDB respondió HTTP ${resp.status}.")
        resp.bytes == null || resp.bytes.isEmpty() ->
            return CoverDownloadResult(false, "La respuesta de GameTDB estaba vacía.")
    }

    val dir = File(CremaAndroidContext.storageRootPath(), "covers").resolve(system.key)
        .apply { mkdirs() }
    val localFile = File(dir, "$tid.png")
    val savedLocal = runCatching {
        localFile.writeBytes(resp.bytes)
        true
    }.getOrDefault(false)

    // Descargar icono del juego
    runCatching {
        val iconFile = File(dir, "${tid}_icon.png")
        if (!iconFile.exists()) {
            val iconResp = GameTdbArt.fetchIcon(system, tid)
            if (iconResp.status in 200..299 && iconResp.bytes != null && iconResp.bytes.isNotEmpty()) {
                iconFile.writeBytes(iconResp.bytes)
            }
        }
    }

    // Sidecar JSON con la información del juego.
    runCatching {
        val meta = JsonCodec.stringify(
            jsonObjectOf(
                "title_id" to tid,
                "name" to (name ?: tid),
                "system" to system.key,
                "system_name" to system.labelEs,
                "region" to "US",
                "source_url" to url,
                "downloaded_at" to NetworkHelpers.currentIsoUtc(),
                "bytes" to resp.bytes.size,
                "has_icon" to File(dir, "${tid}_icon.png").isFile
            )
        )
        File(dir, "$tid.json").writeText(meta)
    }

    // Copia visible en la Galería (Android 10+).
    var publishedPath: String? = null
    if (Build.VERSION.SDK_INT >= 29) {
        runCatching {
            val resolver = ctx.contentResolver
            val values = ContentValues().apply {
                put(android.provider.MediaStore.Images.Media.DISPLAY_NAME, "$tid.png")
                put(android.provider.MediaStore.Images.Media.MIME_TYPE, "image/png")
                put(
                    android.provider.MediaStore.Images.Media.RELATIVE_PATH,
                    Environment.DIRECTORY_PICTURES + "/CremaCloud/covers"
                )
            }
            val uri = resolver.insert(
                android.provider.MediaStore.Images.Media.EXTERNAL_CONTENT_URI,
                values
            )
            if (uri != null) {
                resolver.openOutputStream(uri)?.use { out -> out.write(resp.bytes) }
                publishedPath = uri.toString()
            }
        }
    }

    return if (savedLocal || publishedPath != null) {
        CoverDownloadResult(
            ok = true,
            message = "Carátula de $tid descargada (${system.labelEs}).",
            savedPath = if (savedLocal) localFile.absolutePath else publishedPath,
            bytesSaved = resp.bytes.size
        )
    } else {
        CoverDownloadResult(false, "No se pudo escribir la carátula en el almacenamiento.")
    }
}

internal actual fun downloadGameCoverVariants(
    title: GameTitle,
    onProgress: (CoverBatchProgress) -> Unit
): CoverBatchResult {
    val root = File(CremaAndroidContext.storageRootPath(), "covers")
    return fetchCoverBatch(root.resolve(title.system.key), title, onProgress)
}

actual fun listDownloadedCovers(): List<DownloadedCover> {
    val root = File(CremaAndroidContext.storageRootPath(), "covers")
    val out = mutableListOf<DownloadedCover>()
    if (root.isDirectory) {
        GameSystem.entries.forEach { system ->
            val dir = File(root, system.key)
            if (!dir.isDirectory) return@forEach
            dir.listFiles()
                ?.filter { it.extension.equals("png", ignoreCase = true) && !it.name.endsWith("_icon.png", ignoreCase = true) }
                ?.forEach { f ->
                    val tid = f.name.removeSuffix(".png")
                    val coverName = runCatching {
                        val meta = File(dir, "$tid.json")
                        if (meta.isFile) JsonCodec.parseObject(meta.readText()).stringOrNull("name") else null
                    }.getOrNull()
                    val iconFile = File(dir, "${tid}_icon.png")
                    val iconPath = if (iconFile.isFile) iconFile.absolutePath else null
                    out.add(
                        DownloadedCover(
                            titleId = tid,
                            name = coverName,
                            system = system,
                            path = f.absolutePath,
                            bytes = f.length().toInt().coerceAtLeast(0),
                            iconPath = iconPath
                        )
                    )
                }
        }
    }
    val respectiveDirs = listOfNotNull(
        File(CremaAndroidContext.storageRootPath(), "Recibidos"),
        File(CremaAndroidContext.storageRootPath(), "CemuSaves"),
        File(CremaAndroidContext.storageRootPath(), "saviocons"),
        android.os.Environment.getExternalStoragePublicDirectory(android.os.Environment.DIRECTORY_DOWNLOADS)?.let { File(it, "CremaCloud") }
    )
    respectiveDirs.forEach { respDir ->
        if (respDir.isDirectory) {
            respDir.walkTopDown().maxDepth(3).forEach { f ->
                if (f.isFile && f.extension.equals("png", ignoreCase = true) && !f.name.endsWith("_icon.png", ignoreCase = true)) {
                    val tid = f.name.removeSuffix(".png").take(16)
                    if (out.none { it.path == f.absolutePath }) {
                        out.add(
                            DownloadedCover(
                                titleId = tid,
                                name = f.nameWithoutExtension,
                                system = GameSystem.WIIU,
                                path = f.absolutePath,
                                bytes = f.length().toInt().coerceAtLeast(0),
                                iconPath = null
                            )
                        )
                    }
                }
            }
        }
    }
    return mergeCoverVariants(root, out)
}

actual fun deleteCoverFile(titleId: String, system: GameSystem): Boolean {
    val dir = File(CremaAndroidContext.storageRootPath(), "covers").resolve(system.key)
    var deletedAny = false
    listOf("$titleId.png", "$titleId.json", "${titleId}_icon.png").forEach { n ->
        val f = File(dir, n)
        if (f.isFile && f.delete()) deletedAny = true
    }
    return deleteCoverVariants(dir, titleId) || deletedAny
}

actual fun deleteAllCovers(system: GameSystem): Int {
    val dir = File(CremaAndroidContext.storageRootPath(), "covers").resolve(system.key)
    if (!dir.isDirectory) return 0
    val files = dir.listFiles().orEmpty().count { it.isFile && it.delete() }
    return files + deleteConsoleCoverVariants(dir)
}

actual fun setActiveCoverVariant(system: GameSystem, titleId: String, variantPath: String?): Boolean {
    val dir = File(CremaAndroidContext.storageRootPath(), "covers").resolve(system.key)
    return pinCoverVariant(dir, titleId, variantPath)
}

internal actual fun discoverRemoteCoverOptions(title: GameTitle, saved: Set<CoverOption>): Sequence<RemoteCoverOption> =
    discoverCoverAlternatives(title, saved)

internal actual fun downloadCoverOption(title: GameTitle, option: RemoteCoverOption): String? {
    val dir = File(CremaAndroidContext.storageRootPath(), "covers").resolve(title.system.key)
    return saveCoverAlternative(dir, title, option)
}

private fun coverPreviewDirectory(): File? = CremaAndroidContext.appContext()?.cacheDir?.resolve("cover-previews")

internal actual fun coverPreviewStorage(): CoverPreviewStorage = coverThumbnailCacheStats(coverPreviewDirectory())

internal actual fun coverPreviewCacheBytes(): Long = coverThumbnailCacheBytes(coverPreviewDirectory())

internal actual fun clearCoverPreviewCache(): Long = clearCoverThumbnailCache(coverPreviewDirectory())

internal actual fun loadRemoteCoverOption(option: RemoteCoverOption): ImageBitmap? =
    loadCachedCoverThumbnail(coverPreviewDirectory(), "variant:${option.url}", ::decodeCoverPreview) {
        val response = GameTdbArt.fetch(option.url, timeoutMs = 2500)
        response.bytes?.takeIf { response.status in 200..299 }
    }

internal actual fun loadRemoteCoverPreview(title: GameTitle): ImageBitmap? =
    loadCachedCoverThumbnail(
        coverPreviewDirectory(),
        "primary:${title.system.key}:${title.titleId.trim().uppercase()}",
        ::decodeCoverPreview
    ) { GameTdbArt.fetchPreview(title) }

private fun decodeCoverPreview(bytes: ByteArray): ImageBitmap? {
    return runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, bounds)
        val options = BitmapFactory.Options().apply {
            inSampleSize = coverSampleSize(bounds.outWidth, bounds.outHeight)
        }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, options)?.asImageBitmap()
    }.getOrNull()
}

private fun coverSampleSize(width: Int, height: Int): Int {
    var sample = 1
    while ((width / sample > 400 || height / sample > 400) && sample < 32) {
        sample *= 2
    }
    return sample
}

actual fun loadCoverPreview(path: String): ImageBitmap? {
    return if (path.startsWith("content://")) {
        val ctx = CremaAndroidContext.appContext() ?: return null
        runCatching {
            val bytes = ctx.contentResolver.openInputStream(android.net.Uri.parse(path))
                ?.use { it.readBytes() } ?: return@runCatching null
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size)?.asImageBitmap()
        }.getOrNull()
    } else {
        runCatching {
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeFile(path, bounds)
            val opts = BitmapFactory.Options().apply {
                inSampleSize = coverSampleSize(bounds.outWidth, bounds.outHeight)
            }
            BitmapFactory.decodeFile(path, opts)?.asImageBitmap()
        }.getOrNull()
    }
}

internal actual fun loadGameIcon(title: GameTitle, allowDownload: Boolean): ImageBitmap? =
    loadCachedCoverThumbnail(coverPreviewDirectory(), "game-icon:" + title.system.key + ":" + title.titleId, ::decodeCoverPreview) {
        if (allowDownload) GameTdbArt.fetchGameIcon(title) else null
    }
