package com.cremacloud.core

import java.net.HttpURLConnection
import java.net.URI

/**
 * Cliente mínimo de la API pública de arte de GameTDB (sin clave API).
 * Fuente: https://gametdb.com · https://art.gametdb.com
 *
 * Proporciona carátulas de juegos de Wii U, Wii, Nintendo DS y Nintendo 3DS a
 * partir del Title ID (p. ej. "WUP-P-ALZP").
 */
object GameTdbArt {
    private const val BASE_URL = "https://art.gametdb.com"
    private const val DEFAULT_REGION = "US"
    private const val TIMEOUT_MS = 8000

    fun coverUrl(system: GameSystem, titleId: String): String =
        "$BASE_URL/${system.artPath}/cover/$DEFAULT_REGION/en/$titleId.png"

    data class Response(val status: Int, val bytes: ByteArray?)

    /**
     * Realiza un GET y devuelve el código HTTP y el cuerpo.
     * status == -1 indica error de red/infraestructura.
     */
    fun fetch(url: String, timeoutMs: Int = TIMEOUT_MS): Response {
        return runCatching {
            val conn = (URI.create(url).toURL().openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                connectTimeout = timeoutMs
                readTimeout = timeoutMs
                instanceFollowRedirects = true
                useCaches = false
                setRequestProperty("User-Agent", "CremaCloud/1.0 (Wii U / DS / 3DS)")
            }
            try {
                val code = conn.responseCode
                val stream = if (code in 200..299) conn.inputStream else conn.errorStream
                Response(code, stream?.use { it.readBytes() })
            } finally {
                conn.disconnect()
            }
        }.getOrElse { Response(-1, null) }
    }

    fun isValidTitleId(titleId: String): Boolean {
        val cleaned = titleId.trim().uppercase()
        return cleaned.isNotEmpty() && cleaned.length <= 16 && cleaned.all { it.isLetterOrDigit() }
    }
}
