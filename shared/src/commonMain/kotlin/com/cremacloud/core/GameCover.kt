package com.cremacloud.core

import androidx.compose.ui.graphics.ImageBitmap

/**
 * Sistemas soportados para la descarga de carátulas. Todos se pueden jugar en o
 * junto a una Wii U (Wii U, Wii, Nintendo DS y Nintendo 3DS).
 */
enum class GameSystem(val key: String, val labelEs: String, val artPath: String) {
    WIIU("wiiu", "Wii U", "wiiu"),
    WII("wii", "Wii", "wii"),
    DS("ds", "Nintendo DS", "ds"),
    N3DS("3ds", "Nintendo 3DS", "3ds")
}

/** Entrada de catálogo: código (Title ID) + nombre del juego. */
data class GameTitle(
    val titleId: String,
    val name: String,
    val system: GameSystem
)

/** Carátula ya descargada en el dispositivo. */
data class DownloadedCover(
    val titleId: String,
    val name: String?,
    val system: GameSystem,
    val path: String,
    val bytes: Int,
    val variants: List<CoverVariant> = emptyList(),
    val iconPath: String? = null,
    val pinnedVariantPath: String? = null,
    val originalPath: String = path,
    val originalBytes: Int = bytes
)

data class CoverVariant(val type: String, val region: String, val path: String, val bytes: Int)

internal data class CoverOption(val type: String, val region: String)

internal data class RemoteCoverOption(val option: CoverOption, val url: String)

internal expect fun discoverRemoteCoverOptions(title: GameTitle, saved: Set<CoverOption>): Sequence<RemoteCoverOption>

internal expect fun loadRemoteCoverOption(option: RemoteCoverOption): ImageBitmap?

internal expect fun downloadCoverOption(title: GameTitle, option: RemoteCoverOption): String?

internal data class CoverBatchProgress(val checked: Int, val total: Int, val saved: Int)

internal data class CoverBatchResult(val saved: Int, val error: String? = null)

internal expect fun downloadGameCoverVariants(
    title: GameTitle,
    onProgress: (CoverBatchProgress) -> Unit
): CoverBatchResult

data class CoverDownloadResult(
    val ok: Boolean,
    val message: String,
    val savedPath: String? = null,
    val bytesSaved: Int = 0
)

/**
 * Descarga la carátula de un juego desde la API pública de GameTDB
 * (https://art.gametdb.com) y la guarda en la carpeta de carátulas del dispositivo.
 *
 * Casos cubiertos: red caída (status -1), 404 (juego no encontrado), HTTP 5xx/4xx,
 * respuesta vacía, escritura fallida, o éxito con ruta del archivo guardado.
 */
expect fun downloadGameCover(
    system: GameSystem,
    titleId: String,
    name: String? = null
): CoverDownloadResult

/** Lista las carátulas descargadas en el dispositivo. */
expect fun listDownloadedCovers(): List<DownloadedCover>

/** Borra la carátula (y su sidecar) de un juego concreto. */
expect fun deleteCoverFile(titleId: String, system: GameSystem): Boolean

/**
 * Borra todas las carátulas de una consola. Devuelve cuántas se eliminaron.
 */
expect fun deleteAllCovers(system: GameSystem): Int

/** Cambia la carátula activa principal por una variante guardada. */
expect fun setActiveCoverVariant(system: GameSystem, titleId: String, variantPath: String?): Boolean

/** Carga en memoria una carátula (PNG) para mostrarla como imagen. */
expect fun loadCoverPreview(path: String): ImageBitmap?

/** Carga una vista previa desde GameTDB sin escribir archivos de carátulas. */
internal expect fun loadRemoteCoverPreview(title: GameTitle): ImageBitmap?

internal expect fun coverPreviewCacheBytes(): Long

/** Clears preview files and returns their remaining size in bytes. */
internal expect fun clearCoverPreviewCache(): Long

internal expect fun loadGameIcon(title: GameTitle, allowDownload: Boolean): ImageBitmap?
