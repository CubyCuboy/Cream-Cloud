package com.cremacloud.core

import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.toComposeImageBitmap
import com.cremacloud.network.NetworkHelpers
import org.jetbrains.skia.Image
import java.io.File

actual fun downloadGameCover(
    system: GameSystem,
    titleId: String,
    name: String?
): CoverDownloadResult {
    val tid = titleId.trim().uppercase()
    if (!GameTdbArt.isValidTitleId(tid)) {
        return CoverDownloadResult(false, "Código inválido: \"$titleId\".")
    }

    val url = GameTdbArt.coverUrl(system, tid)
    val resp = GameTdbArt.fetch(url)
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

    val base = File(System.getProperty("user.home"), "CremaCloudServer")
    val dir = base.resolve("covers").resolve(system.key).apply { mkdirs() }
    val dest = File(dir, "$tid.png")
    val saved = runCatching {
        dest.writeBytes(resp.bytes)
        true
    }.getOrDefault(false)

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
                "bytes" to resp.bytes.size
            )
        )
        File(dir, "$tid.json").writeText(meta)
    }

    return if (!saved) {
        CoverDownloadResult(false, "No se pudo escribir la carátula en $dest")
    } else {
        CoverDownloadResult(
            ok = true,
            message = "Carátula de $tid descargada (${system.labelEs}).",
            savedPath = dest.absolutePath,
            bytesSaved = resp.bytes.size
        )
    }
}

actual fun listDownloadedCovers(): List<DownloadedCover> {
    val root = File(System.getProperty("user.home"), "CremaCloudServer/covers")
    if (!root.isDirectory) return emptyList()
    val out = mutableListOf<DownloadedCover>()
    GameSystem.entries.forEach { system ->
        val dir = File(root, system.key)
        if (!dir.isDirectory) return@forEach
        dir.listFiles()?.filter { it.extension.equals("png", ignoreCase = true) }?.forEach { f ->
            val tid = f.name.removeSuffix(".png")
            val coverName = runCatching {
                val meta = File(dir, "$tid.json")
                if (meta.isFile) JsonCodec.parseObject(meta.readText()).stringOrNull("name") else null
            }.getOrNull()
            out.add(
                DownloadedCover(
                    titleId = tid,
                    name = coverName,
                    system = system,
                    path = f.absolutePath,
                    bytes = f.length().toInt().coerceAtLeast(0)
                )
            )
        }
    }
    return out.sortedBy { (it.name ?: it.titleId).lowercase() }
}

actual fun deleteCoverFile(titleId: String, system: GameSystem): Boolean {
    val dir = File(System.getProperty("user.home"), "CremaCloudServer/covers").resolve(system.key)
    var deletedAny = false
    listOf("$titleId.png", "$titleId.json").forEach { n ->
        val f = File(dir, n)
        if (f.isFile && f.delete()) deletedAny = true
    }
    return deletedAny
}

actual fun deleteAllCovers(system: GameSystem): Int {
    val dir = File(System.getProperty("user.home"), "CremaCloudServer/covers").resolve(system.key)
    if (!dir.isDirectory) return 0
    return dir.listFiles()?.count { it.isFile && it.delete() } ?: 0
}

actual fun loadCoverPreview(path: String): ImageBitmap? {
    return runCatching {
        Image.makeFromEncoded(File(path).readBytes()).toComposeImageBitmap()
    }.getOrNull()
}
