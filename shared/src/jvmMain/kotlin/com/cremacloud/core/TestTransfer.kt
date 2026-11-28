// TestTransfer.kt – utilities for LAN transfer (PC side)
package com.cremacloud.core

import java.io.File
import java.net.Socket
import java.nio.charset.Charset

/**
 * Sends a file to the Android app listening on [ip]:[port].
 * The Android side exposes POST /upload handled by EmbeddedLocalServer.
 */
fun sendFileToAndroid(ip: String, port: Int = 8080, file: File): Boolean {
    if (!file.isFile) return false
    val boundary = "----CremaBoundary${System.currentTimeMillis()}"
    val crlf = "\r\n"
    val urlPath = "/upload"

    val socket = Socket(ip, port)
    socket.getOutputStream().use { out ->
        // HTTP request line & headers
        out.write("POST $urlPath HTTP/1.1$crlf".toByteArray())
        out.write("Host: $ip:$port$crlf".toByteArray())
        out.write("Content-Type: multipart/form-data; boundary=$boundary$crlf".toByteArray())
        out.write("Connection: close$crlf$crlf".toByteArray())

        // File part
        out.write("--$boundary$crlf".toByteArray())
        out.write(
            "Content-Disposition: form-data; name=\"file\"; filename=\"${file.name}\"$crlf".toByteArray()
        )
        out.write("Content-Type: application/octet-stream$crlf$crlf".toByteArray())
        file.inputStream().use { it.copyTo(out) }
        out.write(crlf.toByteArray())

        // End multipart
        out.write("--$boundary--$crlf".toByteArray())
        out.flush()
    }

    // Read response line (e.g., HTTP/1.1 200 OK)
    val response = socket.getInputStream().bufferedReader(Charset.defaultCharset()).readLine()
    socket.close()
    return response?.contains("200") == true
}

/**
 * Downloads a file from the Android app (GET /download/{name}) and stores it in [destDir].
 */
fun fetchFileFromAndroid(ip: String, remoteName: String, destDir: File, port: Int = 8080): File? {
    val url = "http://$ip:$port/download/$remoteName"
    return try {
        val connection = java.net.URL(url).openConnection()
        connection.getInputStream().use { input ->
            destDir.mkdirs()
            val target = File(destDir, remoteName)
            target.outputStream().use { output -> input.copyTo(output) }
            target
        }
    } catch (e: Exception) {
        e.printStackTrace()
        null
    }
}
