package com.cremacloud.network

import com.cremacloud.core.tr

import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.JsonCodec
import com.cremacloud.core.JsonValue
import com.cremacloud.core.LocalClientTransport
import com.cremacloud.core.PingResponse
import com.cremacloud.core.StorageProvider
import com.cremacloud.core.TestPacketAck
import com.cremacloud.core.jsonObjectOf
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withContext
import java.io.IOException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.Proxy
import java.net.SocketTimeoutException
import java.net.URI
import java.nio.charset.StandardCharsets
import java.util.UUID

class HttpLocalClient(
    private val connectTimeoutMs: Int = 4000,
    private val readTimeoutMs: Int = 8000
) : LocalClientTransport {

    override suspend fun pingForQuality(baseUrl: String): PingResponse =
        HttpLocalClient(connectTimeoutMs = 700, readTimeoutMs = 900).ping(baseUrl)

    override suspend fun ping(baseUrl: String): PingResponse = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val startedNs = System.nanoTime()
        val (code, bodyBytes) = executeHttp("GET", "$normalized/api/v1/ping", null, null)
        val elapsedMs = ((System.nanoTime() - startedNs) / 1_000_000L).coerceAtLeast(1L)
        if (code !in 200..299) {
            throw IOException(tr("core_http_ping", code, String(bodyBytes, StandardCharsets.UTF_8)))
        }
        val obj = JsonCodec.parseObject(String(bodyBytes, StandardCharsets.UTF_8))
        PingResponse(
            app = obj.stringOrNull("app") ?: CremaProtocol.APP_NAME,
            protocolVersion = obj.intOrNull("protocol_version") ?: CremaProtocol.SCHEMA_VERSION,
            deviceName = obj.stringOrNull("device_name") ?: "Desconocido",
            deviceType = DeviceType.fromWire(obj.stringOrNull("device_type") ?: ""),
            timestamp = obj.stringOrNull("timestamp") ?: "",
            roundTripMs = elapsedMs
        )
    }

    override suspend fun sendTestPacket(
        baseUrl: String, senderName: String, senderDeviceType: DeviceType, message: String, payloadSizeBytes: Int
    ): TestPacketAck = sendPacket(baseUrl, senderName, senderDeviceType, message, payloadSizeBytes, null)

    override suspend fun connectTestPacket(
        baseUrl: String, senderName: String, senderDeviceType: DeviceType, message: String,
        payloadSizeBytes: Int, reconnectChallenge: String
    ): TestPacketAck = sendPacket(baseUrl, senderName, senderDeviceType, message, payloadSizeBytes, reconnectChallenge)

    private suspend fun sendPacket(
        baseUrl: String, senderName: String, senderDeviceType: DeviceType, message: String,
        payloadSizeBytes: Int, reconnectChallenge: String?
    ): TestPacketAck = withContext(Dispatchers.IO) {
        val normalized = NetworkHelpers.normalizeBaseUrl(baseUrl)
        val safeSize = payloadSizeBytes.coerceIn(16, 1024 * 1024)
        val payloadBytes = buildTestPayload(message, safeSize)
        val sha256 = NetworkHelpers.sha256Hex(payloadBytes)
        val packetId = UUID.randomUUID().toString()
        val sentAt = NetworkHelpers.currentIsoUtc()

        val requestJson = JsonCodec.stringify(
            jsonObjectOf(
                "packet_id" to packetId,
                "sender_name" to senderName.ifBlank { "CremaClient" },
                "sender_device_type" to senderDeviceType.wireValue,
                "message" to message,
                "payload_base64" to NetworkHelpers.encodeBase64(payloadBytes),
                "payload_size_bytes" to payloadBytes.size,
                "sha256" to sha256,
                "sent_at" to sentAt,
                "reconnect_challenge" to reconnectChallenge
            )
        )

        val startedNs = System.nanoTime()
        val (code, respBytes) = executeHttp(
            method = "POST",
            fullUrl = "$normalized/api/v1/test-packet",
            contentType = "application/json; charset=utf-8",
            body = requestJson.toByteArray(StandardCharsets.UTF_8)
        )
        val elapsedMs = ((System.nanoTime() - startedNs) / 1_000_000L).coerceAtLeast(1L)
        val respText = String(respBytes, StandardCharsets.UTF_8)
        if (code !in 200..299) {
            throw IOException(tr("core_http_send_packet", code, respText))
        }

        val obj = JsonCodec.parseObject(respText)
        TestPacketAck(
            packetId = obj.stringOrNull("packet_id") ?: packetId,
            status = obj.stringOrNull("status") ?: "ack",
            verifiedSha256 = obj.boolOrNull("verified_sha256") ?: false,
            payloadSizeBytes = obj.intOrNull("payload_size_bytes") ?: payloadBytes.size,
            serverName = obj.stringOrNull("server_name") ?: "Servidor",
            serverDeviceType = DeviceType.fromWire(obj.stringOrNull("server_device_type") ?: ""),
            receivedAt = obj.stringOrNull("received_at") ?: "",
            echoMessage = obj.stringOrNull("echo_message") ?: message,
            roundTripMs = elapsedMs
        )
    }

    override suspend fun discoverServers(
        discoveryPort: Int,
        timeoutMs: Int
    ): List<DiscoveredServer> = withContext(Dispatchers.IO) {
        coroutineScope {
            val http = async { discoverServersByHttp() }
            val udp = try {
                discoverServersByUdp(discoveryPort, timeoutMs)
            } catch (_: IOException) {
                emptyList()
            }
            (udp + http.await()).distinctBy { it.baseUrl }
        }
    }

    internal fun discoverServersByUdp(
        discoveryPort: Int,
        timeoutMs: Int,
        broadcastAddresses: List<InetAddress> = NetworkHelpers.enumerateBroadcastAddresses(),
        directAddresses: List<String> = if (discoveryPort == CremaProtocol.DEFAULT_DISCOVERY_PORT)
            NetworkHelpers.nearbyPrivateIpv4Addresses() else emptyList()
    ): List<DiscoveredServer> {
        if (broadcastAddresses.isEmpty() && directAddresses.isEmpty()) return emptyList()
        val found = LinkedHashMap<String, DiscoveredServer>()
        val probeBytes = CremaProtocol.DISCOVERY_REQUEST_MAGIC.toByteArray(StandardCharsets.UTF_8)
        val unicast = directAddresses.iterator()

        DatagramSocket().use { socket ->
            socket.broadcast = true
            socket.soTimeout = 25

            for (addr in broadcastAddresses) {
                runCatching {
                    socket.send(DatagramPacket(probeBytes, probeBytes.size, addr, discoveryPort))
                }
            }

            val deadline = System.nanoTime() + timeoutMs.coerceIn(300, 5000) * 1_000_000L
            val recvBuf = ByteArray(1024)
            while (System.nanoTime() < deadline) {
                repeat(16) {
                    if (unicast.hasNext()) {
                        val address = InetAddress.getByName(unicast.next())
                        runCatching { socket.send(DatagramPacket(probeBytes, probeBytes.size, address, discoveryPort)) }
                    }
                }
                try {
                    val packet = DatagramPacket(recvBuf, recvBuf.size)
                    socket.receive(packet)
                    val host = packet.address?.hostAddress ?: continue
                    val jsonStr = String(packet.data, packet.offset, packet.length, StandardCharsets.UTF_8)
                    val obj = runCatching { JsonCodec.parseObject(jsonStr) }.getOrNull() ?: continue
                    if (obj.stringOrNull("app") != CremaProtocol.APP_NAME) continue
                    val httpPort = obj.intOrNull("http_port") ?: CremaProtocol.DEFAULT_HTTP_PORT
                    val server = DiscoveredServer(
                        deviceName = obj.stringOrNull("device_name") ?: host,
                        deviceType = DeviceType.fromWire(obj.stringOrNull("device_type") ?: ""),
                        host = host,
                        port = httpPort,
                        protocolVersion = obj.intOrNull("protocol_version") ?: CremaProtocol.SCHEMA_VERSION
                    )
                    found["$host:$httpPort"] = server
                } catch (_: SocketTimeoutException) {
                    // Continue waiting until overall deadline.
                }
            }
        }
        return found.values.toList()
    }

    private suspend fun discoverServersByHttp(): List<DiscoveredServer> = coroutineScope {
        NetworkHelpers.nearbyPrivateIpv4Addresses().map { host ->
            async(discoveryDispatcher) { probeHttpServer(host) }
        }.awaitAll().filterNotNull()
    }

    internal fun probeHttpServer(host: String, port: Int = CremaProtocol.DEFAULT_HTTP_PORT): DiscoveredServer? {
        val url = URI.create("http://$host:$port/api/v1/ping").toURL()
        val connection = (url.openConnection(Proxy.NO_PROXY) as HttpURLConnection).apply {
            connectTimeout = 500
            readTimeout = 650
            instanceFollowRedirects = false
            setRequestProperty("X-Crema-Discovery", "1")
        }
        try {
            if (connection.responseCode != 200) return null
            val bytes = ByteArray(4096)
            val deadline = System.nanoTime() + 800_000_000L
            val json = connection.inputStream.use { stream ->
                var size = 0
                while (size < bytes.size) {
                    if (System.nanoTime() >= deadline) return null
                    val count = stream.read(bytes, size, bytes.size - size)
                    if (count < 0) break
                    size += count
                }
                if (size == bytes.size) return null
                String(bytes, 0, size, StandardCharsets.UTF_8)
            }
            val reply = runCatching { JsonCodec.parseObject(json) }.getOrNull() ?: return null
            if (reply.stringOrNull("app") != CremaProtocol.APP_NAME ||
                reply.intOrNull("protocol_version") != CremaProtocol.SCHEMA_VERSION ||
                reply.stringOrNull("status") != "ok") return null
            val type = DeviceType.entries.firstOrNull { it.wireValue == reply.stringOrNull("device_type") }
                ?: return null
            return DiscoveredServer(reply.stringOrNull("device_name") ?: host, type, host, port, CremaProtocol.SCHEMA_VERSION)
        } catch (_: IOException) {
            return null
        } catch (_: IllegalArgumentException) {
            return null
        } finally {
            connection.disconnect()
        }
    }

    private companion object {
        val discoveryDispatcher = Dispatchers.IO.limitedParallelism(32)
    }

    internal fun executeHttp(
        method: String,
        fullUrl: String,
        contentType: String?,
        body: ByteArray?
    ): Pair<Int, ByteArray> {
        val conn = (URI.create(fullUrl).toURL().openConnection() as HttpURLConnection).apply {
            requestMethod = method
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            useCaches = false
            if (body != null) {
                doOutput = true
                if (contentType != null) {
                    setRequestProperty("Content-Type", contentType)
                }
                setFixedLengthStreamingMode(body.size)
            }
        }
        try {
            if (body != null) {
                conn.outputStream.use { it.write(body) }
            }
            val code = conn.responseCode
            val stream = if (code in 200..399) conn.inputStream else conn.errorStream
            val responseBytes = stream?.use { it.readBytes() } ?: ByteArray(0)
            return code to responseBytes
        } finally {
            conn.disconnect()
        }
    }

    private fun buildTestPayload(message: String, targetSize: Int): ByteArray {
        val seed = (message.ifBlank { "crema-cloud-test" } + "|").toByteArray(StandardCharsets.UTF_8)
        val out = ByteArray(targetSize)
        var offset = 0
        while (offset < targetSize) {
            val copyLen = minOf(seed.size, targetSize - offset)
            System.arraycopy(seed, 0, out, offset, copyLen)
            offset += copyLen
        }
        return out
    }
}

class HttpStorageProvider(
    rawBaseUrl: String,
    private val client: HttpLocalClient = HttpLocalClient()
) : StorageProvider {
    private val baseUrl = NetworkHelpers.normalizeBaseUrl(rawBaseUrl)

    override suspend fun listTitles(): List<String> = withContext(Dispatchers.IO) {
        val (code, bytes) = client.executeHttp("GET", "$baseUrl/api/v1/storage/titles", null, null)
        if (code !in 200..299) {
            throw IOException(tr("core_http_titles", code))
        }
        val obj = JsonCodec.parseObject(String(bytes, StandardCharsets.UTF_8))
        val arr = obj.arrayOrNull("titles")?.items.orEmpty()
        arr.mapNotNull { (it as? JsonValue.Str)?.value }
    }

    override suspend fun listSlots(titleId: String): List<Int> = withContext(Dispatchers.IO) {
        val tid = CremaProtocol.normalizeTitleId(titleId)
        val (code, bytes) = client.executeHttp("GET", "$baseUrl/api/v1/storage/titles/$tid/slots", null, null)
        if (code !in 200..299) {
            throw IOException(tr("core_http_slots", code, tid))
        }
        val obj = JsonCodec.parseObject(String(bytes, StandardCharsets.UTF_8))
        val arr = obj.arrayOrNull("slots")?.items.orEmpty()
        arr.mapNotNull { (it as? JsonValue.Num)?.asInt() }
    }

    override suspend fun downloadBytes(remotePath: String): ByteArray? = withContext(Dispatchers.IO) {
        val endpoint = mapStoragePathToEndpoint(remotePath)
        val (code, bytes) = client.executeHttp("GET", "$baseUrl$endpoint", null, null)
        if (code == 404) return@withContext null
        if (code !in 200..299) {
            throw IOException(tr("core_http_download_path", code, remotePath))
        }
        bytes
    }

    override suspend fun uploadBytes(remotePath: String, bytes: ByteArray) {
        withContext(Dispatchers.IO) {
            val endpoint = mapStoragePathToEndpoint(remotePath)
            val contentType = if (remotePath.endsWith(".json")) {
                "application/json; charset=utf-8"
            } else {
                "application/zip"
            }
            val (code, resp) = client.executeHttp("PUT", "$baseUrl$endpoint", contentType, bytes)
            if (code !in 200..299) {
                throw IOException(tr("core_http_upload_path", code, remotePath, String(resp, StandardCharsets.UTF_8)))
            }
        }
    }

    override suspend fun deleteSlot(titleId: String, slot: Int) {
        withContext(Dispatchers.IO) {
            val tid = CremaProtocol.normalizeTitleId(titleId)
            val validSlot = CremaProtocol.validateSlot(slot)
            val (code, resp) = client.executeHttp(
                "DELETE",
                "$baseUrl/api/v1/storage/titles/$tid/slots/$validSlot",
                null,
                null
            )
            if (code !in 200..299) {
                throw IOException(tr("core_http_delete_slot", code, validSlot, tid, String(resp, StandardCharsets.UTF_8)))
            }
        }
    }

    private fun mapStoragePathToEndpoint(remotePath: String): String {
        val parts = remotePath.trim('/').split('/')
        // Expected: WiiUCloudSync/v1/<TITLE_ID>/slot_<N>/<filename>
        require(
            parts.size == 5 &&
                parts[0] == "WiiUCloudSync" &&
                parts[1] == "v${CremaProtocol.SCHEMA_VERSION}" &&
                parts[3].startsWith("slot_")
        ) {
            tr("core_remote_path_invalid", remotePath)
        }
        val tid = CremaProtocol.normalizeTitleId(parts[2])
        val slot = CremaProtocol.validateSlot(parts[3].removePrefix("slot_").toInt())
        val file = parts[4]
        return "/api/v1/storage/titles/$tid/slots/$slot/$file"
    }
}
