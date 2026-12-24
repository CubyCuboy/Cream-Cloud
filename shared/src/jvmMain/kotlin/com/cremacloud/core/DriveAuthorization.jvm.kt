package com.cremacloud.core

import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import com.sun.jna.platform.win32.Crypt32Util
import com.sun.net.httpserver.HttpServer
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import java.awt.Desktop
import java.io.File
import java.net.HttpURLConnection
import java.net.InetSocketAddress
import java.net.URI
import java.net.URLDecoder
import java.net.URLEncoder
import java.security.MessageDigest
import java.security.SecureRandom
import java.util.Base64
import java.util.Locale
import java.util.prefs.Preferences

private const val GOOGLE_TOKEN = "https://oauth2.googleapis.com/token"

@Composable
internal actual fun rememberDriveAuthorization(): DriveAuthorization = remember { DesktopDriveAuthorization() }

private class DesktopDriveAuthorization : DriveAuthorization {
    private val preferences = Preferences.userRoot().node("com/cremacloud/google_drive")
    private val random = SecureRandom()
    private var pendingRefresh: String? = null

    override fun savedAccount(): DriveAccount? {
        if (preferences.getByteArray("refresh", null) == null) return null
        val email = preferences.get("email", null) ?: return null
        val folder = preferences.get("folder", null) ?: return null
        return DriveAccount(email, folder, preferences.get("displayName",null), preferences.get("photoUrl",null))
    }

    override suspend fun signIn(): String? = withContext(Dispatchers.IO) {
        val (clientId, clientSecret) = credentials()
        check(System.getProperty("os.name").lowercase(Locale.ROOT).startsWith("windows")) {
            tr("desktop_drive_windows")
        }
        val verifier = randomToken()
        val state = randomToken()
        val challenge = Base64.getUrlEncoder().withoutPadding().encodeToString(
            MessageDigest.getInstance("SHA-256").digest(verifier.encodeToByteArray())
        )
        val response = CompletableDeferred<String?>()
        val server = HttpServer.create(InetSocketAddress("127.0.0.1", 0), 0)
        val redirect = "http://127.0.0.1:${server.address.port}/oauth/callback"
        try {
            server.createContext("/oauth/callback") { exchange ->
                val params = exchange.requestURI.rawQuery.orEmpty().split('&').mapNotNull { parameter ->
                    val parts = parameter.split('=', limit = 2)
                    if (parts.size == 2) parts[0] to runCatching { URLDecoder.decode(parts[1], "UTF-8") }.getOrNull()
                    else null
                }.toMap()
                val valid = exchange.requestMethod == "GET" &&
                    exchange.requestURI.path == "/oauth/callback" && params["state"] == state &&
                    (params["code"] != null || params["error"] != null)
                val message = when {
                    !valid -> tr("desktop_drive_invalid_request")
                    params["code"] == null -> tr("desktop_drive_cancelled")
                    else -> tr("desktop_drive_callback")
                }.encodeToByteArray()
                try {
                    exchange.responseHeaders.set("Content-Type", "text/plain; charset=UTF-8")
                    exchange.responseHeaders.set("Cache-Control", "no-store")
                    exchange.sendResponseHeaders(if (valid) 200 else 400, message.size.toLong())
                    exchange.responseBody.use { it.write(message) }
                } finally {
                    exchange.close()
                    if (valid) response.complete(params["code"])
                }
            }
            server.start()
            val query = form(
                "client_id" to clientId, "redirect_uri" to redirect, "response_type" to "code",
                "scope" to DRIVE_SCOPE, "code_challenge" to challenge, "code_challenge_method" to "S256",
                "state" to state, "access_type" to "offline", "prompt" to "select_account consent"
            )
            Desktop.getDesktop().browse(URI.create("https://accounts.google.com/o/oauth2/v2/auth?$query"))
            val code = withTimeoutOrNull(180_000) { response.await() }
                ?: return@withContext null
            val token = post(GOOGLE_TOKEN,
                "client_id" to clientId, "client_secret" to clientSecret, "code" to code,
                "redirect_uri" to redirect, "code_verifier" to verifier, "grant_type" to "authorization_code")
            pendingRefresh = token.stringOrNull("refresh_token")
                ?: error(tr("desktop_drive_no_refresh"))
            token.string("access_token")
        } finally {
            server.stop(0)
        }
    }

    override suspend fun accessToken(account: DriveAccount): String = withContext(Dispatchers.IO) {
        val (clientId, clientSecret) = credentials()
        val encrypted = preferences.getByteArray("refresh", null)
            ?: error(tr("desktop_drive_relink"))
        val refresh = Crypt32Util.cryptUnprotectData(encrypted).decodeToString()
        post(GOOGLE_TOKEN,
            "client_id" to clientId, "client_secret" to clientSecret,
            "refresh_token" to refresh, "grant_type" to "refresh_token").string("access_token")
    }

    override fun rememberAccount(account: DriveAccount) {
        val refresh = checkNotNull(pendingRefresh)
        val encrypted = Crypt32Util.cryptProtectData(refresh.encodeToByteArray())
        preferences.put("email", account.email)
        preferences.put("folder", account.folderId)
        if (account.displayName == null) preferences.remove("displayName") else preferences.put("displayName",account.displayName)
        if (account.photoUrl == null) preferences.remove("photoUrl") else preferences.put("photoUrl",account.photoUrl)
        preferences.putByteArray("refresh", encrypted)
        preferences.flush()
        pendingRefresh = null
    }

    override fun rememberProfile(account:DriveAccount) {
        if(savedAccount()?.email!=account.email || savedAccount()?.folderId!=account.folderId) return
        if (account.displayName == null) preferences.remove("displayName") else preferences.put("displayName",account.displayName)
        if (account.photoUrl == null) preferences.remove("photoUrl") else preferences.put("photoUrl",account.photoUrl)
        preferences.flush()
    }

    override suspend fun signOut(): Unit = withContext(Dispatchers.IO) {
        preferences.remove("refresh")
        preferences.remove("email")
        preferences.remove("folder")
        preferences.remove("displayName")
        preferences.remove("photoUrl")
        preferences.flush()
    }

    private fun credentials(): Pair<String, String> {
        val environmentId = System.getenv("CREMACLOUD_DRIVE_CLIENT_ID")?.trim()
        val environmentSecret = System.getenv("CREMACLOUD_DRIVE_CLIENT_SECRET")?.trim()
        if (environmentId != null || environmentSecret != null) {
            check(!environmentId.isNullOrEmpty() && !environmentSecret.isNullOrEmpty()) {
                tr("desktop_drive_configure_client")
            }
            return environmentId to environmentSecret
        }

        val profile = System.getenv("LOCALAPPDATA")
            ?: error(tr("desktop_drive_no_private_folder"))
        val file = File(profile, "CreamCloud/Credenciales/Windows/cliente-oauth.json")
        check(file.isFile) {
            tr("desktop_drive_missing_oauth")
        }
        val client = try {
            JsonCodec.parseObject(file.readText()).objOrNull("installed")
        } catch (_: Exception) {
            error(tr("desktop_drive_unreadable_json"))
        }
        val id = client?.stringOrNull("client_id")?.trim()
        val secret = client?.stringOrNull("client_secret")?.trim()
        check(!id.isNullOrEmpty() && !secret.isNullOrEmpty()) {
            tr("desktop_drive_invalid_client")
        }
        return id to secret
    }

    private fun randomToken(): String =
        Base64.getUrlEncoder().withoutPadding().encodeToString(ByteArray(32).also(random::nextBytes))

    private fun form(vararg fields: Pair<String, String>): String =
        fields.joinToString("&") { (key, value) -> "$key=${URLEncoder.encode(value, "UTF-8")}" }

    private fun post(endpoint: String, vararg fields: Pair<String, String>): JsonValue.Obj {
        val connection = URI.create(endpoint).toURL().openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = 15_000
            connection.readTimeout = 20_000
            connection.instanceFollowRedirects = false
            connection.requestMethod = "POST"
            connection.doOutput = true
            connection.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            val body = form(*fields).encodeToByteArray()
            connection.setFixedLengthStreamingMode(body.size)
            connection.outputStream.use { it.write(body) }
            val status = connection.responseCode
            check(status in 200..299) { tr("desktop_drive_denied") }
            val payload = connection.inputStream.bufferedReader().use { it.readText() }
            return if (payload.isBlank()) jsonObjectOf() else JsonCodec.parseObject(payload)
        } finally {
            connection.disconnect()
        }
    }
}
