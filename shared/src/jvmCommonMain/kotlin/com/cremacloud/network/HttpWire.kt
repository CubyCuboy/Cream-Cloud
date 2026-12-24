package com.cremacloud.network

import java.io.BufferedInputStream
import java.io.ByteArrayOutputStream
import java.io.EOFException
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.charset.StandardCharsets

internal const val WIIU_TEST_PATH = "/wiiu/test"
internal const val WIIU_TEST_MAX_BYTES = 4096

internal data class HttpRequest(
    val method: String,
    val path: String,
    val headers: Map<String, String>,
    val body: ByteArray
)

internal class HttpParseException(val statusCode: Int, message: String) : IOException(message)

internal object HttpWire {
    private const val MAX_HEADER_BYTES = 16 * 1024
    private const val MAX_BODY_BYTES = 64 * 1024 * 1024

    fun readRequest(rawInput: InputStream): HttpRequest? {
        val input = BufferedInputStream(rawInput, 8192)
        val headerBytes = readUntilHeaderEnd(input) ?: return null
        val headerText = String(headerBytes, StandardCharsets.ISO_8859_1)
        val lines = headerText.split("\r\n", "\n")
        val requestLine = lines.firstOrNull()?.trim().orEmpty()
        if (requestLine.isEmpty()) return null

        val parts = requestLine.split(' ')
        if (parts.size < 2) {
            throw HttpParseException(400, "Malformed HTTP request line")
        }
        val method = parts[0].uppercase()
        val rawTarget = parts[1]
        val path = rawTarget.substringBefore('?')

        val headers = LinkedHashMap<String, String>()
        for (i in 1 until lines.size) {
            val line = lines[i]
            if (line.isEmpty()) continue
            val colon = line.indexOf(':')
            if (colon > 0) {
                val key = line.substring(0, colon).trim().lowercase()
                val value = line.substring(colon + 1).trim()
                headers[key] = value
            }
        }

        val contentLength = headers["content-length"]?.toIntOrNull() ?: 0
        val maxBodyBytes = if(method=="POST"&&path=="/api/v1/backup-slots/query") 256 else if (method == "POST" && path == WIIU_TEST_PATH) WIIU_TEST_MAX_BYTES else MAX_BODY_BYTES
        if (contentLength < 0 || contentLength > maxBodyBytes) {
            throw HttpParseException(413, "Content-Length out of bounds: $contentLength")
        }

        val body = if (contentLength > 0) {
            readExactBytes(input, contentLength)
        } else {
            ByteArray(0)
        }

        return HttpRequest(method = method, path = path, headers = headers, body = body)
    }

    fun writeResponse(
        output: OutputStream,
        statusCode: Int,
        reasonPhrase: String,
        contentType: String,
        body: ByteArray,
        extraHeaders: Map<String, String> = emptyMap()
    ) {
        val header = buildString {
            append("HTTP/1.1 ").append(statusCode).append(' ').append(reasonPhrase).append("\r\n")
            append("Content-Type: ").append(contentType).append("\r\n")
            append("Content-Length: ").append(body.size).append("\r\n")
            extraHeaders.forEach { (key, value) ->
                require(key.startsWith("X-Crema-") && value.none { it == '\r' || it == '\n' })
                append(key).append(": ").append(value).append("\r\n")
            }
            append("Access-Control-Allow-Origin: *\r\n")
            append("Connection: close\r\n")
            append("\r\n")
        }
        output.write(header.toByteArray(StandardCharsets.ISO_8859_1))
        if (body.isNotEmpty()) {
            output.write(body)
        }
        output.flush()
    }

    fun writeJson(output: OutputStream, statusCode: Int, reasonPhrase: String, json: String) {
        writeResponse(
            output = output,
            statusCode = statusCode,
            reasonPhrase = reasonPhrase,
            contentType = "application/json; charset=utf-8",
            body = json.toByteArray(StandardCharsets.UTF_8)
        )
    }

    private fun readUntilHeaderEnd(input: InputStream): ByteArray? {
        val buf = ByteArrayOutputStream()
        var matchState = 0
        while (true) {
            val b = input.read()
            if (b == -1) {
                return if (buf.size() == 0) null else throw HttpParseException(400, "Incomplete HTTP headers")
            }
            buf.write(b)
            if (buf.size() > MAX_HEADER_BYTES) {
                throw HttpParseException(431, "HTTP headers exceed $MAX_HEADER_BYTES bytes")
            }
            // Match \r\n\r\n or \n\n
            matchState = when {
                matchState == 0 && b == '\r'.code -> 1
                matchState == 1 && b == '\n'.code -> 2
                matchState == 2 && b == '\r'.code -> 3
                matchState == 3 && b == '\n'.code -> return buf.toByteArray()
                matchState == 2 && b == '\n'.code -> return buf.toByteArray()
                b == '\r'.code -> 1
                b == '\n'.code -> 2
                else -> 0
            }
        }
    }

    private fun readExactBytes(input: InputStream, length: Int): ByteArray {
        val out = ByteArray(length)
        var offset = 0
        while (offset < length) {
            val read = input.read(out, offset, length - offset)
            if (read == -1) {
                throw EOFException("Unexpected EOF while reading body ($offset/$length bytes)")
            }
            offset += read
        }
        return out
    }
}
