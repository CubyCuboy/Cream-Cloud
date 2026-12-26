package com.cremacloud.network

import com.cremacloud.core.tr

import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.acceptsDockProbe
import com.cremacloud.core.DeviceType
import com.cremacloud.core.JsonCodec
import com.cremacloud.core.JsonValue
import com.cremacloud.core.LocalServerEngine
import com.cremacloud.core.LocalServerState
import com.cremacloud.core.ReceivedTestPacket
import com.cremacloud.core.VerifiedPeer
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.testtransfer.TestTransferServerBridge
import com.cremacloud.testtransfer.TestTransferServerStore
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.withContext
import java.io.File
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.net.SocketException
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.UUID
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

class EmbeddedLocalServer internal constructor(
    internal val testTransferStore: TestTransferServerStore
) : LocalServerEngine {
    constructor() : this(TestTransferServerStore())

    private val _state = MutableStateFlow(
        LocalServerState(localAddresses = NetworkHelpers.enumerateLocalLanIpv4Addresses())
    )
    override val state: StateFlow<LocalServerState> = _state.asStateFlow()

    private val _receivedPackets = MutableStateFlow<List<ReceivedTestPacket>>(emptyList())
    override val receivedPackets: StateFlow<List<ReceivedTestPacket>> = _receivedPackets.asStateFlow()

    private val _verifiedPeers = MutableStateFlow<List<VerifiedPeer>>(emptyList())
    override val verifiedPeers: StateFlow<List<VerifiedPeer>> = _verifiedPeers.asStateFlow()

    private val _remoteDisconnects = MutableSharedFlow<String>(extraBufferCapacity = 16)
    override val remoteDisconnects = _remoteDisconnects.asSharedFlow()
    // A voluntary close is not a transport timeout. Only a fresh, deliberate
    // connection attempt can consume this one-use challenge for this address
    // and the previously verified device identity.
    private data class ClosedPeer(val challenge: String, val name: String, val type: DeviceType)
    private val closedPeers = java.util.concurrent.ConcurrentHashMap<String, ClosedPeer>()
    private val peerSessionLock = Any()

    private fun rememberClosed(peer: VerifiedPeer) {
        closedPeers[peer.peerIp] = ClosedPeer(UUID.randomUUID().toString(), peer.peerName, peer.peerDeviceType)
    }
    private val probeStartTimes = java.util.concurrent.ConcurrentHashMap<String, Pair<String?, Long>>()
    private val _peerDisconnects = MutableSharedFlow<com.cremacloud.core.PeerDisconnect>(extraBufferCapacity = 16)
    override val peerDisconnects = _peerDisconnects.asSharedFlow()

    override fun closePeer(peerIp: String): Boolean = synchronized(peerSessionLock) {
        val peer = _verifiedPeers.value.firstOrNull { it.peerIp == peerIp && it.isReady } ?: return false
        rememberClosed(peer)
        testTransferStore.clearResume(peerIp)
        probeStartTimes.remove(peerIp)
        reportedReadyIps.remove(peerIp)
        pingedIps.remove(peerIp)
        peerLastSeen.remove(peerIp)
        _verifiedPeers.update { list -> list.filterNot { it.peerIp == peerIp } }
        return true
    }

    private val pingedIps = java.util.concurrent.ConcurrentHashMap.newKeySet<String>()
    private val reportedReadyIps = java.util.concurrent.ConcurrentHashMap.newKeySet<String>()
    private val peerLastSeen = java.util.concurrent.ConcurrentHashMap<String, Long>()
    private val verifiedIdentity = java.util.concurrent.ConcurrentHashMap<String, Pair<String, DeviceType>>()

    private val lock = Any()
    private var serverSocket: ServerSocket? = null
    private var discoverySocket: DatagramSocket? = null
    private var executor: ExecutorService? = null
    @Volatile
    private var activeDeviceName: String = "CremaNode"
    private var activeDeviceType: DeviceType = DeviceType.WINDOWS_CEMU
    private var activeStorageDir: File = File(".")

    override suspend fun start(
        port: Int,
        discoveryPort: Int,
        deviceName: String,
        deviceType: DeviceType,
        storageRoot: String
    ) = withContext(Dispatchers.IO) {
        stopInternal()

        val cleanName = deviceName.trim().ifEmpty { "CremaNode" }
        val baseRoot = File(storageRoot)
        val rootDir = baseRoot.resolve("WiiUCloudSync").resolve("v${CremaProtocol.SCHEMA_VERSION}")
        rootDir.mkdirs()
        testTransferStore.configureStorageRoot(baseRoot.absolutePath)

        try {
            val httpSocket = ServerSocket(port, 50, InetAddress.getByName("0.0.0.0"))
            val boundHttpPort = httpSocket.localPort
            val pool = Executors.newCachedThreadPool()

            synchronized(lock) {
                serverSocket = httpSocket
                executor = pool
                activeDeviceName = cleanName
                activeDeviceType = deviceType
                activeStorageDir = rootDir
            }

            pool.submit { acceptHttpLoop(httpSocket, pool) }
            pool.submit { expireInactivePeers(httpSocket) }

            val boundDiscoveryPort = if (discoveryPort >= 0) {
                startUdpDiscoveryResponder(discoveryPort, boundHttpPort, pool)
            } else {
                null
            }

            val ips = NetworkHelpers.enumerateLocalLanIpv4Addresses()
            _state.value = LocalServerState(
                isRunning = true,
                port = boundHttpPort,
                discoveryPort = discoveryPort,
                deviceName = cleanName,
                storageRoot = rootDir.absolutePath,
                localAddresses = ips,
                statusKey = "core_server_active_port",
                boundDiscoveryPort = boundDiscoveryPort,
                lastError = null
            )
        } catch (t: Throwable) {
            stopInternal()
            val msg = t.message ?: t::class.simpleName ?: tr("core_server_start_error")
            _state.update {
                it.copy(
                    isRunning = false,
                    localAddresses = NetworkHelpers.enumerateLocalLanIpv4Addresses(),
                    statusKey = "core_server_start_failed",
                    boundDiscoveryPort = null,
                    lastError = msg
                )
            }
        }
    }

    override suspend fun stop() = withContext(Dispatchers.IO) {
        stopInternal()
        clearConnections()
        _state.update {
            it.copy(
                isRunning = false,
                localAddresses = NetworkHelpers.enumerateLocalLanIpv4Addresses(),
                statusKey = "core_server_stopped",
                boundDiscoveryPort = null
            )
        }
    }

    override fun clearPackets() {
        _receivedPackets.value = emptyList()
        clearConnections()
        testTransferStore.clearAll()
    }

    override fun publishDockProbe(peerIp: String, status: com.cremacloud.core.DockProbeStatus): Boolean {
        while (true) {
            val rows = _verifiedPeers.value
            val peer = rows.firstOrNull { it.peerIp == peerIp && it.isReady } ?: return false
            if (!acceptsDockProbe(peer.dockProbe, status)) return false
            if (_verifiedPeers.compareAndSet(rows, rows.map { if (it == peer) it.copy(dockProbe = status) else it })) {
                if (status.phase == com.cremacloud.core.DockProbePhase.RUNNING) {
                    probeStartTimes.compute(peerIp) { _, old ->
                        old?.takeIf { it.first == status.requestId } ?: (status.requestId to System.nanoTime())
                    }
                } else probeStartTimes.computeIfPresent(peerIp) { _, old -> old.takeUnless { it.first == status.requestId } }
                return true
            }
        }
    }

    override fun clearConnections() = synchronized(peerSessionLock) {
        _verifiedPeers.value.filter { it.isReady }.forEach(::rememberClosed)
        _verifiedPeers.value = emptyList()
        pingedIps.clear()
        reportedReadyIps.clear()
        peerLastSeen.clear()
        probeStartTimes.clear()
    }

    override fun updateDeviceName(name: String) {
        activeDeviceName = name.trim().ifEmpty { "CremaNode" }
        _state.update { it.copy(deviceName = activeDeviceName) }
    }

    override fun refreshLocalAddresses() {
        val ips = NetworkHelpers.enumerateLocalLanIpv4Addresses()
        _state.update { it.copy(localAddresses = ips) }
    }

    private fun startUdpDiscoveryResponder(
        discoveryPort: Int,
        boundHttpPort: Int,
        pool: ExecutorService
    ): Int? {
        return try {
            val udp = DatagramSocket(discoveryPort, InetAddress.getByName("0.0.0.0")).apply {
                broadcast = true
            }
            synchronized(lock) {
                discoverySocket = udp
            }
            pool.submit { acceptDiscoveryLoop(udp, boundHttpPort) }
            udp.localPort
        } catch (_: Throwable) {
            null
        }
    }

    private fun acceptHttpLoop(httpSocket: ServerSocket, pool: ExecutorService) {
        while (!httpSocket.isClosed) {
            try {
                val client = httpSocket.accept()
                pool.submit { handleClientSocket(client) }
            } catch (_: SocketException) {
                break
            } catch (_: Throwable) {
                if (httpSocket.isClosed) break
            }
        }
    }

    private fun expireInactivePeers(socket: ServerSocket) {
        while (!socket.isClosed) {
            try {
                Thread.sleep(3_000)
            } catch (_: InterruptedException) {
                return
            }
            val now = System.nanoTime()
            probeStartTimes.forEach { (ip, record) ->
                if (now - record.second > 10_000_000_000L && probeStartTimes.remove(ip, record)) {
                    publishDockProbe(ip, com.cremacloud.core.DockProbeStatus(
                        com.cremacloud.core.DockProbePhase.TIMED_OUT, requestId = record.first))
                }
            }
            peerLastSeen.forEach { (ip, lastSeen) ->
                if (now - lastSeen > 18_000_000_000L && peerLastSeen.remove(ip, lastSeen)) {
                    reportedReadyIps.remove(ip)
                    pingedIps.remove(ip)
                    val lost = _verifiedPeers.value.firstOrNull { it.peerIp == ip && it.isReady }
                    _verifiedPeers.update { peers -> peers.filterNot { it.peerIp == ip } }
                    lost?.let { _peerDisconnects.tryEmit(com.cremacloud.core.PeerDisconnect(it, false)) }
                }
            }
        }
    }

    private fun acceptDiscoveryLoop(udp: DatagramSocket, httpPort: Int) {
        val buffer = ByteArray(1024)
        while (!udp.isClosed) {
            try {
                val packet = DatagramPacket(buffer, buffer.size)
                udp.receive(packet)
                val payload = String(packet.data, packet.offset, packet.length, StandardCharsets.UTF_8).trim()
                if (payload == CremaProtocol.DISCOVERY_REQUEST_MAGIC) {
                    val replyJson = JsonCodec.stringify(
                        jsonObjectOf(
                            "app" to CremaProtocol.APP_NAME,
                            "protocol_version" to CremaProtocol.SCHEMA_VERSION,
                            "device_name" to activeDeviceName,
                            "device_type" to activeDeviceType.wireValue,
                            "http_port" to httpPort
                        )
                    )
                    val replyBytes = replyJson.toByteArray(StandardCharsets.UTF_8)
                    val replyPacket = DatagramPacket(
                        replyBytes,
                        replyBytes.size,
                        packet.address,
                        packet.port
                    )
                    udp.send(replyPacket)
                }
            } catch (_: SocketException) {
                break
            } catch (_: Throwable) {
                if (udp.isClosed) break
            }
        }
    }

    private fun handleClientSocket(socket: Socket) {
        try {
            socket.use { client ->
                client.soTimeout = 15_000
                val remoteIp = client.inetAddress?.hostAddress ?: "desconocido"
                val output = client.getOutputStream()
                try {
                    val req = HttpWire.readRequest(client.getInputStream()) ?: return
                    routeRequest(req, remoteIp, output)
                } catch (e: HttpParseException) {
                    val errJson = JsonCodec.stringify(jsonObjectOf("error" to (e.message ?: "Bad Request")))
                    runCatching { HttpWire.writeJson(output, e.statusCode, "Bad Request", errJson) }
                } catch (t: Throwable) {
                    val errJson = JsonCodec.stringify(
                        jsonObjectOf("error" to (t.message ?: t::class.simpleName ?: "Internal Error"))
                    )
                    runCatching { HttpWire.writeJson(output, 500, "Internal Server Error", errJson) }
                }
            }
        } catch (_: Throwable) {
            // Nunca permitir que una excepción de conexión tire el proceso.
        }
    }

    private fun routeRequest(req: HttpRequest, remoteIp: String, output: java.io.OutputStream) {
        // Every data path, even the older non-resumable protocol, respects a
        // deliberate close. Discovery and the reconnect handshake stay visible.
        if (closedPeers.containsKey(remoteIp) &&
            (req.path == WIIU_TEST_PATH || req.path.startsWith("/api/v1/test-files") ||
             req.path.startsWith("/api/v1/storage/") || req.path=="/api/v1/backup-slots/query")) {
            HttpWire.writeJson(output, 403, "Forbidden", "{\"closed_by_server\":true}")
            return
        }
        when {
            req.method == "GET" && req.path == "/api/v1/ping" -> {
                if (req.headers["x-crema-discovery"] != "1") pingedIps.add(remoteIp)
                val body = JsonCodec.stringify(
                    jsonObjectOf(
                        "app" to CremaProtocol.APP_NAME,
                        "protocol_version" to CremaProtocol.SCHEMA_VERSION,
                        "device_name" to activeDeviceName,
                        "device_type" to activeDeviceType.wireValue,
                        "timestamp" to NetworkHelpers.currentIsoUtc(),
                        "status" to "ok"
                    )
                )
                HttpWire.writeJson(output, 200, "OK", body)
            }

            req.method == "GET" && req.path == "/api/v1/verify-status" -> {
                val selfReady = _verifiedPeers.value.any { it.peerIp == remoteIp && it.isReady }
                val reportedReady = reportedReadyIps.contains(remoteIp)
                val explicitlyClosed = closedPeers.containsKey(remoteIp)
                val mutual = !explicitlyClosed && (selfReady || reportedReady)
                if (mutual) peerLastSeen[remoteIp] = System.nanoTime()
                if (selfReady && mutual) {
                    val rtt=req.headers["x-crema-live-rtt-ms"]?.toLongOrNull()?.takeIf{it in 0L..60_000L}
                    _verifiedPeers.update { list->list.map { if(it.peerIp==remoteIp && it.isReady && rtt!=null)it.copy(liveLatencyMs=rtt) else it } }
                }
                val peers = _verifiedPeers.value.filter { it.peerIp == remoteIp }.map { p ->
                    jsonObjectOf(
                        "name" to p.peerName,
                        "type" to p.peerDeviceType.wireValue,
                        "ip" to p.peerIp,
                        "ping" to p.pingVerified,
                        "packet" to p.packetVerified
                    )
                }
                val body = JsonCodec.stringify(
                    jsonObjectOf(
                        "mutual_verified" to mutual,
                        "closed_by_server" to explicitlyClosed,
                        "reconnect_challenge" to closedPeers[remoteIp]?.challenge,
                        "reported_ready" to reportedReady,
                        "server_name" to activeDeviceName,
                        "server_device_type" to activeDeviceType.wireValue,
                        "peers" to peers,
                        "recent_activity" to if (selfReady && mutual) testTransferStore.recentForPeer(remoteIp) else emptyList(),
                        "dock_probe_phase" to _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady }?.dockProbe?.phase?.name,
                        "dock_probe_ms" to _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady }?.dockProbe?.latencyMs,
                        "dock_measure_here" to _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady }?.dockProbe?.measureHere,
                        "dock_request_id" to _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady }?.dockProbe?.requestId
                    )
                )
                HttpWire.writeJson(output, 200, "OK", body)
            }

            req.method == "POST" && req.path == "/api/v1/verify-report" -> {
                handleVerifyReport(req, remoteIp, output)
            }

            req.method == "POST" && req.path == "/api/v1/connection/close" -> {
                synchronized(peerSessionLock) {
                    val departed = _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady }
                    // An unknown caller may not clear a peer's active data or create a close.
                    if (departed != null && closePeer(remoteIp)) {
                        _remoteDisconnects.tryEmit(remoteIp)
                        _peerDisconnects.tryEmit(com.cremacloud.core.PeerDisconnect(departed, true))
                    }
                }
                HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("closed" to true)))
            }

            req.method == "POST" && req.path == "/api/v1/backup-slots/query" -> {
                val verified=_verifiedPeers.value.firstOrNull { it.peerIp==remoteIp && it.isReady }
                    ?: throw HttpParseException(403,"Verify LAN before checking backup slots")
                if(closedPeers.containsKey(remoteIp)||req.body.size !in 1..256)
                    throw HttpParseException(403,"Backup slot query denied")
                val request=runCatching{JsonCodec.parseObject(String(req.body,StandardCharsets.UTF_8))}.getOrNull()
                    ?: throw HttpParseException(400,"Invalid slot check")
                val scope=request.stringOrNull("scope")?.takeIf{Regex("[0-9a-f]{64}").matches(it)}
                    ?: throw HttpParseException(400,"Invalid slot check")
                if(request.int("schema")!=1)throw HttpParseException(400,"Unsupported slot check")
                val result=testTransferStore.lookupBackupSlots(verified.peerName,remoteIp,verified.peerDeviceType.wireValue,scope)
                // A disconnect during disk inspection invalidates the result.
                if(closedPeers.containsKey(remoteIp)||_verifiedPeers.value.none{it.peerIp==remoteIp&&it.isReady&&it.peerName==verified.peerName&&it.peerDeviceType==verified.peerDeviceType})
                    throw HttpParseException(403,"Connection closed")
                HttpWire.writeJson(output,200,"OK",JsonCodec.stringify(jsonObjectOf(
                    "schema" to 1,"scope" to scope,"status" to if(result.partial)"partial" else "complete","matches" to result.matches)))
            }

            req.method == "POST" && req.path == "/api/v1/test-packet" -> {
                handleTestPacket(req, remoteIp, output)
            }

            req.method == "POST" && req.path == WIIU_TEST_PATH -> {
                testTransferStore.handleWiiUTest(req, remoteIp, output)
            }

            req.method == "POST" && req.path == "/api/v1/test-files/clear-history" -> {
                testTransferStore.clearAll()
                HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("cleared" to true)))
            }

            req.path.startsWith("/api/v1/test-files") -> {
                if (req.path == "/api/v1/test-files/resume" && req.method == "GET" &&
                    _verifiedPeers.value.none { it.peerIp == remoteIp && it.isReady } &&
                    !closedPeers.containsKey(remoteIp)) {
                    // Capability negotiation remains interoperable with legacy unpaired clients.
                    HttpWire.writeJson(output, 404, "Not Found", "{}")
                    return
                }
                if ((req.path == "/api/v1/test-files/resume" && req.method == "POST") ||
                    req.path.startsWith("/api/v1/test-files/outbox-block/") ||
                    req.path.startsWith("/api/v1/test-files/outbox-ack/") ||
                    req.path.startsWith("/api/v1/test-files/outbox-deny/")) {
                    val verified = _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady }
                    val permitted = !closedPeers.containsKey(remoteIp) && verified != null
                    if (!permitted) throw HttpParseException(403, "Verify LAN before resuming")
                    if (req.path == "/api/v1/test-files/resume") {
                        val sender = req.headers["x-crema-sender"]?.let { java.net.URLDecoder.decode(it, "UTF-8") }
                        val type = req.headers["x-crema-device-type"]
                        if (sender != verified.peerName || type != verified.peerDeviceType.wireValue)
                            throw HttpParseException(403, "Resume peer identity mismatch")
                    }
                    peerLastSeen[remoteIp] = System.nanoTime()
                }
                testTransferStore.handleRequest(req, remoteIp, output)
            }

            req.method == "GET" && req.path == "/api/v1/test-packets" -> {
                val items = _receivedPackets.value.map { pkt ->
                    jsonObjectOf(
                        "packet_id" to pkt.packetId,
                        "sender_name" to pkt.senderName,
                        "sender_device_type" to pkt.senderDeviceType.wireValue,
                        "sender_address" to pkt.senderAddress,
                        "message" to pkt.message,
                        "payload_size_bytes" to pkt.payloadSizeBytes,
                        "sha256" to pkt.sha256,
                        "sha256_valid" to pkt.sha256Valid,
                        "sent_at" to pkt.sentAt,
                        "received_at" to pkt.receivedAt
                    )
                }
                HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("packets" to items)))
            }

            req.path.startsWith("/api/v1/storage/") -> {
                handleStorageRequest(req, output)
            }

            else -> {
                val body = JsonCodec.stringify(jsonObjectOf("error" to "Not Found", "path" to req.path))
                HttpWire.writeJson(output, 404, "Not Found", body)
            }
        }
    }

    private fun handleTestPacket(req: HttpRequest, remoteIp: String, output: java.io.OutputStream) {
        val jsonText = String(req.body, StandardCharsets.UTF_8)
        val obj = JsonCodec.parseObject(jsonText)

        val packetId = obj.stringOrNull("packet_id") ?: UUID.randomUUID().toString()
        val senderName = obj.stringOrNull("sender_name")?.ifBlank { "Desconocido" } ?: "Desconocido"
        val senderType = DeviceType.fromWire(obj.stringOrNull("sender_device_type") ?: "")
        val message = obj.stringOrNull("message") ?: ""
        val payloadBase64 = obj.stringOrNull("payload_base64") ?: ""
        val declaredSize = obj.intOrNull("payload_size_bytes") ?: 0
        val declaredSha = obj.stringOrNull("sha256")?.lowercase() ?: ""
        val sentAt = obj.stringOrNull("sent_at") ?: NetworkHelpers.currentIsoUtc()

        val decodedBytes = NetworkHelpers.decodeBase64(payloadBase64)
        val actualSha = NetworkHelpers.sha256Hex(decodedBytes)
        val shaValid = declaredSha == actualSha && decodedBytes.size == declaredSize
        val receivedAt = NetworkHelpers.currentIsoUtc()

        val record = ReceivedTestPacket(
            packetId = packetId,
            senderName = senderName,
            senderDeviceType = senderType,
            senderAddress = remoteIp,
            message = message,
            payloadSizeBytes = decodedBytes.size,
            sha256 = actualSha,
            sha256Valid = shaValid,
            sentAt = sentAt,
            receivedAt = receivedAt
        )

        _receivedPackets.update { current ->
            (listOf(record) + current).take(100)
        }

        if (!shaValid) {
            val errJson = JsonCodec.stringify(
                jsonObjectOf(
                    "status" to "error",
                    "error" to "SHA-256 o tamaño inválido",
                    "expected_sha256" to declaredSha,
                    "actual_sha256" to actualSha,
                    "expected_size" to declaredSize,
                    "actual_size" to decodedBytes.size
                )
            )
            HttpWire.writeJson(output, 400, "Bad Request", errJson)
            return
        }

        synchronized(peerSessionLock) {
            val retired = closedPeers[remoteIp]
            val challenge = obj.stringOrNull("reconnect_challenge")
            if ((retired == null && challenge != null) ||
                (retired != null && (challenge != retired.challenge || senderName != retired.name || senderType != retired.type))) {
                HttpWire.writeJson(output, 403, "Forbidden", "{\"closed_by_server\":true}")
                return
            }
            val hadPing = pingedIps.contains(remoteIp)
            if (hadPing) {
                if (retired != null) closedPeers.remove(remoteIp, retired)
                peerLastSeen[remoteIp] = System.nanoTime()
                val peer = VerifiedPeer(
                    peerIp = remoteIp,
                    peerName = senderName,
                    peerDeviceType = senderType,
                    pingVerified = true,
                    packetVerified = true,
                    verifiedAt = receivedAt
                )
                val oldIdentity = verifiedIdentity.put(remoteIp, senderName to senderType)
                if (oldIdentity != null && oldIdentity != (senderName to senderType)) testTransferStore.clearResume(remoteIp)
                _verifiedPeers.update { current ->
                    val old = current.firstOrNull { it.peerIp == remoteIp && it.peerName == senderName && it.peerDeviceType == senderType }
                    (listOf(old ?: peer) + current.filterNot { it.peerIp == remoteIp }).take(20)
                }
            }

            else if (retired != null) {
                HttpWire.writeJson(output, 403, "Forbidden", "{\"closed_by_server\":true}")
                return
            }
        }

        val ackJson = JsonCodec.stringify(
            jsonObjectOf(
                "packet_id" to packetId,
                "status" to "ack",
                "verified_sha256" to true,
                "payload_size_bytes" to decodedBytes.size,
                "server_name" to activeDeviceName,
                "server_device_type" to activeDeviceType.wireValue,
                "received_at" to receivedAt,
                "echo_message" to message
            )
        )
        HttpWire.writeJson(output, 200, "OK", ackJson)
    }

    private fun handleVerifyReport(req: HttpRequest, remoteIp: String, output: java.io.OutputStream) {
        val obj = JsonCodec.parseObject(String(req.body, StandardCharsets.UTF_8))
        val probePhase = obj.stringOrNull("dock_probe_phase")
        if (probePhase != null) {
            val phase = com.cremacloud.core.DockProbePhase.entries.firstOrNull { it.name == probePhase }
            val peer = _verifiedPeers.value.firstOrNull { it.peerIp == remoteIp && it.isReady &&
                it.peerName == obj.stringOrNull("name") && it.peerDeviceType.wireValue == obj.stringOrNull("type") }
            if (peer == null || phase == null) {
                HttpWire.writeJson(output, 409, "Conflict", "{\"ok\":false}")
                return
            }
            val ms = obj.longOrNull("dock_probe_ms")?.takeIf { it in 0L..60_000L }
            val id = obj.stringOrNull("dock_request_id")?.takeIf { it.matches(Regex("[A-Za-z0-9-]{1,64}")) }
            val accepted = publishDockProbe(remoteIp, com.cremacloud.core.DockProbeStatus(phase, ms, requestId = id))
            if (accepted) HttpWire.writeJson(output, 200, "OK", "{\"ok\":true}")
            else HttpWire.writeJson(output, 409, "Conflict", "{\"ok\":false}")
            return
        }
        val success = obj.boolOrNull("success") ?: false
        synchronized(peerSessionLock) {
            if (closedPeers.containsKey(remoteIp)) {
                HttpWire.writeJson(output, 403, "Forbidden", "{\"closed_by_server\":true}")
                return
            }
            if (success) {
                peerLastSeen[remoteIp] = System.nanoTime()
                reportedReadyIps.add(remoteIp)
            } else {
                reportedReadyIps.remove(remoteIp)
            }
        }
        HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("ok" to true)))
    }

    private fun handleStorageRequest(req: HttpRequest, output: java.io.OutputStream) {
        val subPath = req.path.removePrefix("/api/v1/storage")
        if (req.method == "GET" && subPath == "/titles") {
            val titles = activeStorageDir.listFiles()
                ?.filter { it.isDirectory && runCatching { CremaProtocol.normalizeTitleId(it.name) }.isSuccess }
                ?.map { it.name.uppercase() }
                ?.sorted()
                .orEmpty()
            HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("titles" to titles)))
            return
        }

        val segments = subPath.trim('/').split('/')
        // /titles/{titleId}/slots
        if (req.method == "GET" && segments.size == 3 && segments[0] == "titles" && segments[2] == "slots") {
            val tid = CremaProtocol.normalizeTitleId(segments[1])
            val titleDir = File(activeStorageDir, tid)
            val slots = CremaProtocol.VALID_SLOTS.filter { slot ->
                val slotDir = File(titleDir, "slot_$slot")
                File(slotDir, "metadata.json").isFile || File(slotDir, "save.zip").isFile
            }
            HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("slots" to slots)))
            return
        }

        // /titles/{titleId}/slots/{slot}
        if (req.method == "DELETE" && segments.size == 4 && segments[0] == "titles" && segments[2] == "slots") {
            val tid = CremaProtocol.normalizeTitleId(segments[1])
            val slot = CremaProtocol.validateSlot(segments[3].toInt())
            val slotDir = File(File(activeStorageDir, tid), "slot_$slot")
            if (slotDir.exists()) {
                slotDir.deleteRecursively()
            }
            HttpWire.writeJson(output, 200, "OK", JsonCodec.stringify(jsonObjectOf("deleted" to true)))
            return
        }

        // /titles/{titleId}/slots/{slot}/{filename}
        if (segments.size == 5 && segments[0] == "titles" && segments[2] == "slots") {
            val tid = CremaProtocol.normalizeTitleId(segments[1])
            val slot = CremaProtocol.validateSlot(segments[3].toInt())
            val filename = segments[4]
            if (filename != "save.zip" && filename != "metadata.json") {
                HttpWire.writeJson(output, 400, "Bad Request", JsonCodec.stringify(jsonObjectOf("error" to "Unsupported file")))
                return
            }
            val slotDir = File(File(activeStorageDir, tid), "slot_$slot")
            val targetFile = File(slotDir, filename)

            when (req.method) {
                "GET" -> {
                    if (!targetFile.isFile) {
                        HttpWire.writeJson(output, 404, "Not Found", JsonCodec.stringify(jsonObjectOf("error" to "Not found")))
                        return
                    }
                    val bytes = targetFile.readBytes()
                    val contentType = if (filename == "metadata.json") {
                        "application/json; charset=utf-8"
                    } else {
                        "application/zip"
                    }
                    HttpWire.writeResponse(output, 200, "OK", contentType, bytes)
                }

                "PUT" -> {
                    slotDir.mkdirs()
                    val tmpFile = File(slotDir, "$filename.tmp.${UUID.randomUUID()}")
                    tmpFile.writeBytes(req.body)
                    Files.move(tmpFile.toPath(), targetFile.toPath(), StandardCopyOption.REPLACE_EXISTING)
                    val okJson = JsonCodec.stringify(
                        jsonObjectOf(
                            "stored" to true,
                            "path" to "WiiUCloudSync/v${CremaProtocol.SCHEMA_VERSION}/$tid/slot_$slot/$filename",
                            "size_bytes" to req.body.size
                        )
                    )
                    HttpWire.writeJson(output, 200, "OK", okJson)
                }

                else -> {
                    HttpWire.writeJson(output, 405, "Method Not Allowed", JsonCodec.stringify(jsonObjectOf("error" to "Method Not Allowed")))
                }
            }
            return
        }

        HttpWire.writeJson(output, 404, "Not Found", JsonCodec.stringify(jsonObjectOf("error" to "Not Found")))
    }

    private fun stopInternal() {
        val http: ServerSocket?
        val udp: DatagramSocket?
        val pool: ExecutorService?
        synchronized(lock) {
            http = serverSocket
            udp = discoverySocket
            pool = executor
            serverSocket = null
            discoverySocket = null
            executor = null
        }
        runCatching { http?.close() }
        runCatching { udp?.close() }
        runCatching { pool?.shutdownNow() }
    }
}
