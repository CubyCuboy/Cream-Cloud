package com.cremacloud.core

import java.net.HttpURLConnection
import java.net.URI

internal actual fun isCoverCatalogReachable(system: GameSystem): Boolean =
    listOf("www.gametdb.com", "gametdb.com").any { host ->
        val response = GameTdbArt.fetch(
            "https://$host/${system.artPath}tdb.txt?LANG=EN",
            timeoutMs = 2500,
            requestMethod = "HEAD"
        )
        response.status in 200..299 || response.status == 405
    }

internal actual fun fetchExtendedCoverCatalog(system: GameSystem): List<GameTitle> {
    val filename = "${system.artPath}tdb.txt"
    for (host in listOf("www.gametdb.com", "gametdb.com")) {
        val response = GameTdbArt.fetch(
            "https://$host/$filename?LANG=EN",
            accept = "text/plain, */*;q=0.5"
        )
        if (response.status !in 200..299) continue
        val text = response.bytes?.decodeToString() ?: continue
        val titles = parseCoverCatalog(system, text)
        if (titles.isNotEmpty()) return titles
    }
    return emptyList()
}

/**
 * Cliente para la API pública de arte de GameTDB (https://art.gametdb.com).
 *
 * Proporciona carátulas de juegos de Wii U, Wii, Nintendo DS y Nintendo 3DS a
 * partir del Title ID o código de producto (p. ej. "WUP-P-ALZP", "RVL-SMNE", "A5DE").
 */
object GameTdbArt {
    private const val BASE_URL = "https://art.gametdb.com"
    private const val TIMEOUT_MS = 6000

    data class Response(val status: Int, val bytes: ByteArray?, val finalUrl: String? = null)

    /**
     * Valida si la cadena entregada puede ser un Title ID, código de producto o nombre de código.
     */
    fun isValidTitleId(titleId: String): Boolean {
        val cleaned = titleId.trim()
        return cleaned.isNotEmpty() && cleaned.length <= 32 && cleaned.all {
            it.isLetterOrDigit() || it == '-' || it == '_' || it == ' ' || it == '.'
        }
    }

    /**
     * Genera la lista ordenada de URLs candidatas para un sistema y código dados,
     * probando diferentes subtipos de carátula (cover, cover3D, coverM, coverHQ),
     * regiones (US, EN, ES, PAL, JA, OTHER), variaciones del código y extensiones (.png, .jpg).
     */
    fun buildCandidateUrls(system: GameSystem, titleId: String): List<String> =
        candidateUrls(system, titleId, includeFullCovers = false)

    internal fun batchCandidateUrls(system: GameSystem, titleId: String): List<String> =
        candidateUrls(system, titleId, includeFullCovers = true)

    private fun candidateUrls(system: GameSystem, titleId: String, includeFullCovers: Boolean): List<String> {
        val raw = titleId.trim().uppercase()
        if (raw.isEmpty()) return emptyList()

        val clean = raw.replace("-", "").replace(" ", "").replace("_", "")

        val codeCandidates = mutableListOf<String>()
        codeCandidates.add(raw)
        if (clean != raw) codeCandidates.add(clean)

        // Extracción de códigos según sistema y formato
        when {
            // Wii U product code: WUP-P-ALZP -> ALZP, ALZP01, ALZE01 (US region variation)
            clean.startsWith("WUPP") || clean.startsWith("WUPN") -> {
                if (clean.length >= 8) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add("${code4}01")
                    codeCandidates.add(code4)
                    if (code4.endsWith("P")) {
                        val usCode4 = code4.dropLast(1) + "E"
                        codeCandidates.add("${usCode4}01")
                        codeCandidates.add(usCode4)
                    }
                }
            }
            // Wii product code: RVL-RMCE -> RMCE, RMCE01
            clean.startsWith("RVL") -> {
                if (clean.length >= 7) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add("${code4}01")
                    codeCandidates.add(code4)
                }
            }
            // 3DS product code: CTR-P-ASME -> ASME, ASME01
            clean.startsWith("CTRP") || clean.startsWith("CTRN") -> {
                if (clean.length >= 8) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add(code4)
                    codeCandidates.add("${code4}01")
                }
            }
            // DS product code: NTR-A5DE -> A5DE, A5DE01
            clean.startsWith("NTR") -> {
                if (clean.length >= 7) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add(code4)
                    codeCandidates.add("${code4}01")
                }
            }
            // 4-character ID: ALZE -> ALZE01, ALZE
            clean.length == 4 -> {
                codeCandidates.add("${clean}01")
                if (clean.endsWith("P")) {
                    val usCode = clean.dropLast(1) + "E"
                    codeCandidates.add("${usCode}01")
                    codeCandidates.add(usCode)
                }
            }
            // 6-character ID: ALZE01 -> ALZE01, ALZE
            clean.length == 6 -> {
                codeCandidates.add(clean.take(4))
            }
        }

        val uniqueCodes = if (includeFullCovers) {
            codeCandidates.distinct()
                .filter { code -> code.all { it.isLetterOrDigit() } }
                .sortedBy { code -> if (code.length in 4..6) 0 else 1 }
        } else {
            codeCandidates.distinct()
        }

        val frontTypes = when (system) {
            GameSystem.WIIU -> listOf("cover3D", "cover", "coverHQ", "coverM")
            GameSystem.WII -> listOf("cover", "cover3D", "coverHQ", "coverM")
            GameSystem.DS -> listOf("cover", "coverM", "cover3D", "coverHQ")
            GameSystem.N3DS -> listOf("cover", "coverM", "cover3D", "coverHQ")
        }

        val coverTypes = if (includeFullCovers) {
            frontTypes + listOf("coverfull", "coverfullM", "coverfullHQ")
        } else {
            frontTypes
        }
        val regions = listOf("US", "EN", "ES", "PAL", "JA", "OTHER")
        val exts = when (system) {
            GameSystem.DS, GameSystem.N3DS -> listOf("jpg", "png")
            else -> listOf("png", "jpg")
        }

        val urls = mutableListOf<String>()
        for (code in uniqueCodes) {
            for (type in coverTypes) {
                for (region in regions) {
                    for (ext in exts) {
                        urls.add("$BASE_URL/${system.artPath}/$type/$region/$code.$ext")
                    }
                }
            }
        }
        return urls.distinct()
    }

    /**
     * Intenta descargar la carátula probando las URLs candidatas en orden.
     */
    fun fetchCover(system: GameSystem, titleId: String, timeoutMs: Int = TIMEOUT_MS): Response {
        val urls = buildCandidateUrls(system, titleId)
        if (urls.isEmpty()) return Response(-1, null)

        var lastResp = Response(404, null)
        for (url in urls) {
            val resp = fetch(url, timeoutMs = timeoutMs)
            if (resp.status in 200..299 && resp.bytes != null && resp.bytes.isNotEmpty()) {
                return Response(resp.status, resp.bytes, finalUrl = url)
            }
            if (resp.status != 404) {
                lastResp = resp
            }
        }
        return lastResp
    }

    /**
     * Genera URLs candidatas para descargar el icono del juego (disc, discHQ, discM, icon).
     */
    fun buildIconCandidateUrls(system: GameSystem, titleId: String): List<String> {
        val raw = titleId.trim().uppercase()
        if (raw.isEmpty()) return emptyList()

        val clean = raw.replace("-", "").replace(" ", "").replace("_", "")

        val codeCandidates = mutableListOf<String>()
        codeCandidates.add(raw)
        if (clean != raw) codeCandidates.add(clean)

        when {
            clean.startsWith("WUPP") || clean.startsWith("WUPN") -> {
                if (clean.length >= 8) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add("${code4}01")
                    codeCandidates.add(code4)
                }
            }
            clean.startsWith("RVL") -> {
                if (clean.length >= 7) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add("${code4}01")
                    codeCandidates.add(code4)
                }
            }
            clean.startsWith("CTRP") || clean.startsWith("CTRN") || clean.startsWith("NTR") -> {
                if (clean.length >= 7) {
                    val code4 = clean.takeLast(4)
                    codeCandidates.add(code4)
                    codeCandidates.add("${code4}01")
                }
            }
            clean.length == 4 -> codeCandidates.add("${clean}01")
            clean.length == 6 -> codeCandidates.add(clean.take(4))
        }

        val iconTypes = listOf("disc", "discHQ", "discM", "icon")
        val regions = listOf("US", "EN", "ES", "PAL", "JA", "OTHER")
        val exts = listOf("png", "jpg")

        val urls = mutableListOf<String>()
        for (code in codeCandidates.distinct()) {
            for (type in iconTypes) {
                for (region in regions) {
                    for (ext in exts) {
                        urls.add("$BASE_URL/${system.artPath}/$type/$region/$code.$ext")
                    }
                }
            }
        }
        return urls.distinct()
    }

    /**
     * Intenta descargar el icono del juego desde GameTDB.
     */
    fun fetchIcon(system: GameSystem, titleId: String, timeoutMs: Int = TIMEOUT_MS): Response {
        val urls = buildIconCandidateUrls(system, titleId)
        if (urls.isEmpty()) return Response(-1, null)

        var lastResp = Response(404, null)
        for (url in urls) {
            val resp = fetch(url, timeoutMs = timeoutMs)
            if (resp.status in 200..299 && resp.bytes != null && resp.bytes.isNotEmpty()) {
                return Response(resp.status, resp.bytes, finalUrl = url)
            }
            if (resp.status != 404) {
                lastResp = resp
            }
        }
        return lastResp
    }

    internal fun fetchGameIcon(title: GameTitle): ByteArray? {
        val urls = buildIconCandidateUrls(title.system, title.titleId)
            .filter { "/icon/" in it && it.endsWith(".png") }
        for (url in urls) {
            val response = fetch(url, timeoutMs = 1500)
            if (response.status in 200..299 && response.bytes?.isNotEmpty() == true) return response.bytes
            if (response.status < 0 || response.status >= 500) return null
        }
        return null
    }

    internal fun fetchPreview(title: GameTitle): ByteArray? {
        val urls = candidateUrls(title.system, title.titleId, includeFullCovers = true)
            .filter { url -> "/cover/" in url || "/coverM/" in url || "/cover3D/" in url }
            .sortedBy { url ->
                when {
                    "/US/" in url || "/EN/" in url -> 0
                    else -> 1
                }
            }
        for (url in urls.take(36)) {
            if (Thread.currentThread().isInterrupted) return null
            val response = fetch(url, timeoutMs = 2500)
            when (response.status) {
                -1, 403, 429 -> return null
                in 500..599 -> return null
                in 200..299 -> {
                    val bytes = response.bytes
                    if (bytes != null && bytes.isNotEmpty()) return bytes
                }
            }
        }
        return null
    }

    /**
     * Realiza un GET HTTP y devuelve el código y el cuerpo.
     * status == -1 indica error de red.
     */
    fun fetch(
        url: String,
        timeoutMs: Int = TIMEOUT_MS,
        accept: String = "image/avif,image/webp,image/png,image/jpeg,image/*,*/*;q=0.8",
        requestMethod: String = "GET"
    ): Response {
        return runCatching {
            val conn = (URI.create(url).toURL().openConnection() as HttpURLConnection).apply {
                this.requestMethod = requestMethod
                connectTimeout = timeoutMs
                readTimeout = timeoutMs
                instanceFollowRedirects = true
                useCaches = false
                setRequestProperty(
                    "User-Agent",
                    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
                )
                setRequestProperty("Accept", accept)
                setRequestProperty("Accept-Language", "en-US,en;q=0.9,es;q=0.8")
                setRequestProperty("Referer", "https://gametdb.com/")
            }
            try {
                val code = conn.responseCode
                if (requestMethod == "HEAD") return@runCatching Response(code, null, finalUrl = url)
                val stream = if (code in 200..299) conn.inputStream else conn.errorStream
                Response(code, stream?.use { it.readBytes() }, finalUrl = url)
            } finally {
                conn.disconnect()
            }
        }.getOrElse { Response(-1, null) }
    }
}
