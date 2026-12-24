package com.cremacloud.network

import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.DeviceType
import com.cremacloud.core.JsonCodec
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.testtransfer.HttpTestTransferClient
import com.cremacloud.testtransfer.LanSaveTree
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.testtransfer.TestTransferServerStore
import com.cremacloud.testtransfer.TransferDirection
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.async
import kotlinx.coroutines.flow.first
import java.io.IOException
import java.net.DatagramSocket
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertNull
import kotlin.test.assertTrue

class LocalServerIntegrationTest {

    @Test
    fun interruptedDownloadContinuesOnlyFromConfirmedBlock(): Unit = runBlocking {
        val listener=com.sun.net.httpserver.HttpServer.create(java.net.InetSocketAddress("127.0.0.1",0),0)
        val block=com.cremacloud.testtransfer.ResumeUploadStore.BLOCK
        val payload=ByteArray(block*2+19){i->(i%251).toByte()}
        val offer=com.cremacloud.testtransfer.OutboxFileSummary("resume-test","sample.bin",
            "application/octet-stream",payload.size,NetworkHelpers.sha256Hex(payload),"2026-01-01T00:00:00Z")
        val failing=java.util.concurrent.atomic.AtomicBoolean(true)
        val offsets=java.util.Collections.synchronizedList(mutableListOf<Int>())
        listener.createContext("/api/v1/test-files/"){ exchange->
            try{
                val path=exchange.requestURI.path
                if(path.endsWith("/resume")) {
                    val body="""{"resume_version":1}""".encodeToByteArray()
                    exchange.sendResponseHeaders(200,body.size.toLong())
                    exchange.responseBody.write(body)
                } else if(path.endsWith("/outbox")) {
                    val body=JsonCodec.stringify(jsonObjectOf("files" to listOf(jsonObjectOf(
                        "id" to offer.id,"filename" to offer.filename,"mime_type" to offer.mimeType,
                        "size_bytes" to offer.sizeBytes,"sha256" to offer.sha256,"created_at" to offer.createdAt))))
                        .encodeToByteArray()
                    exchange.sendResponseHeaders(200,body.size.toLong())
                    exchange.responseBody.write(body)
                }else if(path.endsWith("/outbox-block/${offer.id}")) {
                    val offset=exchange.requestHeaders.getFirst("X-Crema-Offset").toInt()
                    offsets.add(offset)
                    if(failing.get() && offset>=block)exchange.sendResponseHeaders(503,-1)
                    else {
                        val bytes=payload.copyOfRange(offset,minOf(offset+block,payload.size))
                        exchange.responseHeaders.add("X-Crema-Offset",offset.toString())
                        exchange.responseHeaders.add("X-Crema-Block-Sha256",NetworkHelpers.sha256Hex(bytes))
                        exchange.sendResponseHeaders(200,bytes.size.toLong())
                        exchange.responseBody.write(bytes)
                    }
                }else exchange.sendResponseHeaders(404,-1)
            }finally{exchange.close()}
        }
        listener.start()
        val url="http://127.0.0.1:${listener.address.port}"
        val client=HttpTestTransferClient()
        try {
            assertFailsWith<IOException> { client.downloadResumable(url,offer,null){} }
            val resumed=client.listOutbox(url).single()
            assertEquals(block,resumed.confirmedBytes)
            failing.set(false);offsets.clear()
            val data=client.downloadResumable(url,resumed,null){}
            assertContentEquals(payload,data)
            assertEquals(listOf(block,block*2),offsets.toList())
            assertEquals(0,client.localDownloadCheckpointBytes(url,offer))
            assertFailsWith<IOException>{client.downloadResumable(url,resumed,null){}}
        }finally{listener.stop(0)}
    }

    @Test
    fun liveHeartbeatMeasuresBothLanRolesAndNeverCompletesAManualTest(): Unit = runBlocking {
        val root=Files.createTempDirectory("cream-live-rtt").toFile()
        val server=EmbeddedLocalServer();val client=HttpLocalClient();val wire=HttpTestTransferClient()
        try{
            server.start(0,-1,"Phone",DeviceType.ANDROID_CEMU,root.absolutePath)
            val url="http://127.0.0.1:"+server.state.value.port
            assertNull(wire.checkMutualVerification(url).liveLatencyMs)
            client.ping(url);client.sendTestPacket(url,"Wii U",DeviceType.WIIU_APP,"probe",64)
            val first=wire.checkMutualVerification(url)
            assertTrue(first.liveLatencyMs?.let{it in 0L..60000L} == true)
            assertNull(server.verifiedPeers.value.single().liveLatencyMs)
            wire.checkMutualVerification(url)
            assertEquals(first.liveLatencyMs,server.verifiedPeers.value.single().liveLatencyMs)
            assertNull(server.verifiedPeers.value.single().dockProbe)
            server.closePeer(server.verifiedPeers.value.single().peerIp)
            assertNull(wire.checkMutualVerification(url).liveLatencyMs)
        }finally{server.stop();root.deleteRecursively()}
    }

    @Test
    fun explicitDeclineRemovesOnlyThatVerifiedPeersOffer():Unit=runBlocking{
        val root=Files.createTempDirectory("cream-decline").toFile()
        val server=EmbeddedLocalServer();val http=HttpLocalClient();val bridge=HttpTestTransferClient()
        try{
            server.start(0,-1,"Desktop",DeviceType.WINDOWS_CEMU,root.absolutePath)
            val url="http://127.0.0.1:"+server.state.value.port
            val store=server.testTransferStore
            val first=store.stageFileForClients(PickedTestFile("first.txt","text/plain",byteArrayOf(1)))
            val other=store.stageFileForClients(PickedTestFile("second.txt","text/plain",byteArrayOf(2)))
            assertTrue(!bridge.declineOutbox(url,first))
            http.ping(url);http.sendTestPacket(url,"Phone",DeviceType.ANDROID_CEMU,"hello",32)
            assertTrue(!bridge.declineOutbox(url,first.copy(sha256="0".repeat(64))))
            assertTrue(bridge.declineOutbox(url,first));assertTrue(bridge.declineOutbox(url,first))
            assertEquals(listOf(other.id),bridge.listOutbox(url).map{it.id})
            assertEquals(setOf(first.id,other.id),store.outboxFiles.value.map{it.id}.toSet())
            assertTrue(bridge.checkMutualVerification(url).mutualVerified)
        }finally{server.stop();root.deleteRecursively()}
    }

    @Test
    fun consentWaitPollsTheDecisionNotTheFileBody(): Unit = runBlocking {
        val listener=com.sun.net.httpserver.HttpServer.create(java.net.InetSocketAddress("127.0.0.1",0),0)
        val polls=java.util.concurrent.atomic.AtomicInteger()
        val uploads=java.util.concurrent.atomic.AtomicInteger()
        var ticket=""
        listener.createContext("/api/v1/test-files/"){exchange->
            val path=exchange.requestURI.path
            val reply=when{
                path.endsWith("/resume")&&exchange.requestMethod=="GET"->200 to """{"resume_version":1}"""
                path.endsWith("/resume")&&exchange.requestMethod=="POST"->{
                    ticket=exchange.requestHeaders.getFirst("X-Crema-Consent-Id");exchange.requestBody.readBytes()
                    uploads.incrementAndGet();202 to """{"status":"awaiting_consent"}"""
                }
                path.endsWith("/consent/$ticket")&&ticket.length==32 && polls.incrementAndGet()<3->
                    202 to """{"status":"awaiting_consent"}"""
                path.endsWith("/consent/$ticket")->201 to """{"status":"stored","verified_sha256":true,"id":"consented"}"""
                else->404 to "{}"
            }
            val b=reply.second.toByteArray();exchange.sendResponseHeaders(reply.first,b.size.toLong())
            exchange.responseBody.use{it.write(b)};exchange.close()
        }
        listener.start()
        try{
            val result=HttpTestTransferClient().uploadFile("http://127.0.0.1:"+listener.address.port,"Phone","android_cemu",
                PickedTestFile("sample.txt","text/plain",byteArrayOf(1,2,3)))
            assertEquals("consented",result.id);assertEquals(1,uploads.get());assertEquals(3,polls.get())
        }finally{listener.stop(0)}
    }

    @Test
    fun usbAndLanRolesShareOnlyTheCurrentRequestResult(): Unit = runBlocking {
        val tabletOrPhone = DeviceType.ANDROID_CEMU
        for ((host, clientType) in listOf(DeviceType.WINDOWS_CEMU to tabletOrPhone, tabletOrPhone to DeviceType.WINDOWS_CEMU)) {
            val root = Files.createTempDirectory("cream-current-probe").toFile()
            val server = EmbeddedLocalServer()
            val transport = HttpLocalClient()
            val bridge = HttpTestTransferClient()
            try {
                server.start(0, -1, "Host", host, root.absolutePath)
                val url = "http://127.0.0.1:" + server.state.value.port
                transport.ping(url)
                transport.sendTestPacket(url, "Cliente", clientType, "Test", 64)
                val ip = server.verifiedPeers.value.single().peerIp
                val request = com.cremacloud.core.DockProbeStatus(com.cremacloud.core.DockProbePhase.RUNNING, measureHere = true, requestId = "request-1")
                assertTrue(server.publishDockProbe(ip, request))
                assertEquals(request, bridge.checkMutualVerification(url).dockProbe)
                val stale = com.cremacloud.core.DockProbeStatus(com.cremacloud.core.DockProbePhase.STABLE, 5, requestId = "old-request")
                assertTrue(!bridge.publishDockProbe(url, "Cliente", clientType.wireValue, stale))
                val result = stale.copy(latencyMs = 14L, requestId = request.requestId)
                assertTrue(bridge.publishDockProbe(url, "Cliente", clientType.wireValue, result))
                assertEquals(result, server.verifiedPeers.value.single().dockProbe)
                val second = request.copy(measureHere = false, requestId = "request-2")
                assertTrue(bridge.publishDockProbe(url, "Cliente", clientType.wireValue, second))
                assertTrue(!bridge.publishDockProbe(url, "Cliente", clientType.wireValue, result))
                val failed = com.cremacloud.core.DockProbeStatus(com.cremacloud.core.DockProbePhase.TIMED_OUT, requestId = "request-2")
                assertTrue(bridge.publishDockProbe(url, "Cliente", clientType.wireValue, failed))
                assertEquals(failed, bridge.checkMutualVerification(url).dockProbe)
                assertTrue(server.closePeer(ip))
                assertTrue(!bridge.publishDockProbe(url, "Cliente", clientType.wireValue, result))
            } finally {
                server.stop()
                root.deleteRecursively()
            }
        }
    }

    @Test
    fun explicitCloseReportsIdentityAndStopsVerificationWithoutStoppingServer(): Unit = runBlocking {
        val root = Files.createTempDirectory("cream-close-peer").toFile()
        val server = EmbeddedLocalServer()
        val transport = HttpLocalClient()
        val bridge = HttpTestTransferClient()
        try {
            server.start(0, -1, "PC", DeviceType.WINDOWS_CEMU, root.absolutePath)
            val url = "http://127.0.0.1:" + server.state.value.port
            suspend fun connect() {
                transport.ping(url)
                transport.sendTestPacket(url, "Samsung", DeviceType.ANDROID_CEMU, "Test", 64)
            }
            connect()
            val peer = server.verifiedPeers.value.single()
            assertTrue(server.closePeer(peer.peerIp))
            assertTrue(server.state.value.isRunning)
            val ended = bridge.checkMutualVerification(url)
            assertTrue(ended.closedByServer)
            assertTrue(!ended.mutualVerified)
            assertEquals("PC", ended.serverName)
            assertTrue(server.verifiedPeers.value.isEmpty())

            // Discovery/ping, automated probes, and stale reports cannot reconnect.
            transport.ping(url)
            assertFailsWith<IOException> { transport.sendTestPacket(url,"Samsung",DeviceType.ANDROID_CEMU,"Recovery",64) }
            assertEquals(ended.reconnectChallenge,bridge.checkMutualVerification(url).reconnectChallenge)
            val token = requireNotNull(ended.reconnectChallenge)
            assertFailsWith<IOException> { transport.connectTestPacket(url,"Other",DeviceType.ANDROID_CEMU,"Test",64,token) }
            transport.connectTestPacket(url,"Samsung",DeviceType.ANDROID_CEMU,"Explicit connect",64,token)
            assertTrue(!bridge.checkMutualVerification(url).closedByServer)
            assertFailsWith<IOException> { transport.connectTestPacket(url,"Samsung",DeviceType.ANDROID_CEMU,"Stale",64,token) }
            val event = kotlinx.coroutines.CoroutineScope(coroutineContext).async(start = kotlinx.coroutines.CoroutineStart.UNDISPATCHED) {
                kotlinx.coroutines.withTimeout(2_000) { server.peerDisconnects.first() }
            }
            assertTrue(bridge.notifyDisconnect(url))
            val notice = event.await()
            assertEquals("Samsung", notice.peer.peerName)
            assertEquals(DeviceType.ANDROID_CEMU, notice.peer.peerDeviceType)
            assertTrue(notice.intentional)
        } finally {
            server.stop()
            root.deleteRecursively()
        }
    }

    @Test
    fun wiiuClientCannotRecoverAfterHostManualCloseOnAndroidOrWindows(): Unit = runBlocking {
        for (hostType in listOf(DeviceType.ANDROID_CEMU,DeviceType.WINDOWS_CEMU)) {
            val root=Files.createTempDirectory("cream-closed-session").toFile()
            val server=EmbeddedLocalServer(); val client=HttpLocalClient(); val wire=HttpTestTransferClient()
            try {
                server.start(0,-1,"Host",hostType,root.absolutePath)
                var url="http://127.0.0.1:"+server.state.value.port
                client.ping(url);client.sendTestPacket(url,"Wii U",DeviceType.WIIU_APP,"First",64)
                val ip=server.verifiedPeers.value.single().peerIp
                assertTrue(server.closePeer(ip))
                val retired=wire.checkMutualVerification(url)
                assertTrue(retired.closedByServer);assertTrue(!retired.mutualVerified)
                val challenge=requireNotNull(retired.reconnectChallenge)
                // The same address and a valid test hash are not enough.
                repeat(3) {
                    client.ping(url)
                    assertFailsWith<IOException>{client.sendTestPacket(url,"Wii U",DeviceType.WIIU_APP,"Automatic recovery",64)}
                    assertTrue(wire.checkMutualVerification(url).closedByServer)
                    assertTrue(server.verifiedPeers.value.isEmpty())
                }
                // Closure survives a host stop/start in this app session.
                server.stop();server.start(0,-1,"Host",hostType,root.absolutePath)
                url="http://127.0.0.1:"+server.state.value.port
                client.ping(url)
                assertEquals(challenge,wire.checkMutualVerification(url).reconnectChallenge)
                assertFailsWith<IOException>{client.connectTestPacket(url,"Wii U",DeviceType.WIIU_APP,"Wrong generation",64,"bad-token")}
                client.connectTestPacket(url,"Wii U",DeviceType.WIIU_APP,"Manual",64,challenge)
                assertTrue(wire.checkMutualVerification(url).mutualVerified)
                assertTrue(server.closePeer(ip))
                val newChallenge=wire.checkMutualVerification(url).reconnectChallenge
                assertTrue(challenge != newChallenge)
                client.ping(url)
                assertFailsWith<IOException>{client.connectTestPacket(url,"Wii U",DeviceType.WIIU_APP,"Stale",64,challenge)}
                assertTrue(wire.checkMutualVerification(url).closedByServer)
            } finally { server.stop();root.deleteRecursively() }
        }
    }

    @Test
    fun dockMeasurementIsSharedOnlyWithTheVerifiedDevice(): Unit = runBlocking {
        val root = Files.createTempDirectory("cream-dock-probe").toFile()
        val server = EmbeddedLocalServer()
        val transport = HttpLocalClient()
        val bridge = HttpTestTransferClient()
        val running = com.cremacloud.core.DockProbeStatus(com.cremacloud.core.DockProbePhase.RUNNING, measureHere = true)
        val measured = com.cremacloud.core.DockProbeStatus(com.cremacloud.core.DockProbePhase.STABLE, 18)
        try {
            server.start(0, -1, "PC", DeviceType.WINDOWS_CEMU, root.absolutePath)
            val url = "http://127.0.0.1:" + server.state.value.port
            assertTrue(!bridge.publishDockProbe(url, "Samsung", DeviceType.ANDROID_CEMU.wireValue, measured))
            transport.ping(url)
            transport.sendTestPacket(url, "Samsung", DeviceType.ANDROID_CEMU, "Test", 64)
            val peerIp = server.verifiedPeers.value.single().peerIp
            assertTrue(server.publishDockProbe(peerIp, running))
            assertEquals(running, bridge.checkMutualVerification(url).dockProbe)
            assertTrue(!bridge.publishDockProbe(url, "Otro equipo", DeviceType.ANDROID_CEMU.wireValue, measured))
            assertTrue(bridge.publishDockProbe(url, "Samsung", DeviceType.ANDROID_CEMU.wireValue, measured))
            assertEquals(measured, server.verifiedPeers.value.single().dockProbe)
            assertEquals(measured, bridge.checkMutualVerification(url).dockProbe)
            bridge.notifyDisconnect(url)
            assertNull(bridge.checkMutualVerification(url).dockProbe)
        } finally {
            server.stop()
            root.deleteRecursively()
        }
    }

    @Test
    fun discoversWiiUIdentityWithoutUdpOrVerifyingConnection(): Unit = runBlocking {
        val root = Files.createTempDirectory("cream-http-discovery").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(0, -1, "Wii U de prueba", DeviceType.WIIU_APP, root.absolutePath)
            assertTrue(server.state.value.isRunning, server.state.value.lastError)
            val client = HttpLocalClient()
            val node = requireNotNull(client.probeHttpServer("127.0.0.1", server.state.value.port))
            assertEquals(DeviceType.WIIU_APP, node.deviceType)
            assertEquals("Wii U de prueba", node.deviceName)
            val ack = client.sendTestPacket(node.baseUrl, "PC", DeviceType.WINDOWS_CEMU, "Prueba", 16)
            assertTrue(ack.verifiedSha256)
            assertTrue(server.verifiedPeers.value.isEmpty())
        } finally {
            server.stop()
            root.deleteRecursively()
        }
    }

    @Test
    fun serverPingAndTestPacketRoundTrip(): Unit = runBlocking {
        val tempRoot = Files.createTempDirectory("crema-cloud-test").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = -1,
                deviceName = "Pixel-Prueba",
                deviceType = DeviceType.ANDROID_CEMU,
                storageRoot = tempRoot.absolutePath
            )
            val state = server.state.value
            assertTrue(state.isRunning, "El servidor debe quedar activo: ${state.lastError}")
            assertTrue(state.port > 0)

            val client = HttpLocalClient()
            val baseUrl = "http://127.0.0.1:${state.port}"

            val pong = client.ping(baseUrl)
            assertEquals(CremaProtocol.APP_NAME, pong.app)
            assertEquals("Pixel-Prueba", pong.deviceName)
            assertEquals(DeviceType.ANDROID_CEMU, pong.deviceType)

            val ack = client.sendTestPacket(
                baseUrl = baseUrl,
                senderName = "PC-Guillermo",
                senderDeviceType = DeviceType.WINDOWS_CEMU,
                message = "Paquete de prueba LAN",
                payloadSizeBytes = 4096
            )
            assertTrue(ack.verifiedSha256)
            assertEquals(4096, ack.payloadSizeBytes)
            assertEquals("Pixel-Prueba", ack.serverName)
            assertEquals("Paquete de prueba LAN", ack.echoMessage)

            val received = server.receivedPackets.value
            assertEquals(1, received.size)
            assertEquals("PC-Guillermo", received[0].senderName)
            assertEquals(DeviceType.WINDOWS_CEMU, received[0].senderDeviceType)
            assertTrue(received[0].sha256Valid)
            assertEquals(4096, received[0].payloadSizeBytes)

            val peers = server.verifiedPeers.value
            assertEquals(1, peers.size)
            assertTrue(peers[0].isReady)
            assertEquals("PC-Guillermo", peers[0].peerName)

            server.updateDeviceName("Celular renombrado")
            assertEquals("Celular renombrado", server.state.value.deviceName)
            assertEquals("Celular renombrado", client.ping(baseUrl).deviceName)
            assertEquals("Celular renombrado", HttpTestTransferClient().checkMutualVerification(baseUrl).serverName)

            val connection = HttpTestTransferClient()
            assertTrue(connection.notifyDisconnect(baseUrl))
            assertTrue(server.verifiedPeers.value.isEmpty())
            assertEquals(false, connection.checkMutualVerification(baseUrl).mutualVerified)
            assertEquals(1, server.receivedPackets.value.size)
        } finally {
            server.stop()
            tempRoot.deleteRecursively()
        }
    }

    @Test
    fun wiiuLanHandshakeWorksWithBothReceiverTypes(): Unit = runBlocking {
        val message = "Prueba LAN desde Wii U"
        val sha = "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"
        val packet = """{"packet_id":"wiiu-test","sender_name":"Wii U","sender_device_type":"wiiu_app","message":"$message","payload_base64":"aGVsbG8=","payload_size_bytes":5,"sha256":"$sha"}"""
        for (receiver in listOf(DeviceType.ANDROID_CEMU, DeviceType.WINDOWS_CEMU)) {
            val root = Files.createTempDirectory("cream-wiiu-handshake").toFile()
            val server = EmbeddedLocalServer()
            try {
                server.start(0, -1, receiver.labelEs, receiver, root.absolutePath)
                assertTrue(server.state.value.isRunning, server.state.value.lastError)
                val baseUrl = "http://127.0.0.1:${server.state.value.port}"
                val client = HttpLocalClient()
                assertEquals(receiver, client.ping(baseUrl).deviceType)

                val (status, body) = client.executeHttp(
                    "POST", "$baseUrl/api/v1/test-packet", "application/json", packet.encodeToByteArray()
                )
                assertEquals(200, status)
                val ack = JsonCodec.parseObject(body.decodeToString())
                assertEquals("ack", ack.stringOrNull("status"))
                assertEquals("wiiu-test", ack.stringOrNull("packet_id"))
                assertEquals(message, ack.stringOrNull("echo_message"))
                assertEquals(true, ack.boolOrNull("verified_sha256"))
                assertEquals(5, ack.intOrNull("payload_size_bytes"))
                assertEquals(DeviceType.WIIU_APP, server.verifiedPeers.value.single().peerDeviceType)
                assertTrue(server.verifiedPeers.value.single().isReady)

                val connection = HttpTestTransferClient()
                assertTrue(connection.checkMutualVerification(baseUrl).mutualVerified)
                assertTrue(connection.notifyDisconnect(baseUrl))
                assertEquals(false, connection.checkMutualVerification(baseUrl).mutualVerified)
                assertTrue(server.verifiedPeers.value.isEmpty())
            } finally {
                server.stop()
                root.deleteRecursively()
            }
        }
    }

    @Test
    fun wiiuPrototypeUploadWorksWithBothReceiverTypes(): Unit = runBlocking {
        for (receiver in listOf(DeviceType.ANDROID_CEMU, DeviceType.WINDOWS_CEMU)) {
            val root = Files.createTempDirectory("cream-wiiu-transfer").toFile()
            val server = EmbeddedLocalServer(TestTransferServerStore { _, _, _, _ -> null })
            try {
                server.start(0, -1, receiver.labelEs, receiver, root.absolutePath)
                assertTrue(server.state.value.isRunning, server.state.value.lastError)
                val url = "http://127.0.0.1:${server.state.value.port}$WIIU_TEST_PATH"
                val client = HttpLocalClient()
                val contents = "Mensaje de Wii U".encodeToByteArray()
                fun send(bytes: ByteArray) =
                    client.executeHttp("POST", url, "application/x-www-form-urlencoded", bytes).first

                assertEquals(201, send(contents))
                assertEquals(201, send(contents))
                assertEquals(400, send(byteArrayOf()))
                assertEquals(413, send(ByteArray(WIIU_TEST_MAX_BYTES + 1)))

                val files = server.testTransferStore.receivedFiles.value
                assertEquals(2, files.size)
                assertEquals(2, files.map { it.savedPath }.toSet().size)
                for (file in files) {
                    assertEquals(DeviceType.WIIU_APP.wireValue, file.peerDeviceType)
                    assertEquals(TransferDirection.RECEIVED_FROM_CLIENT, file.direction)
                    assertEquals(false, file.sha256Valid)
                    assertContentEquals(contents, java.io.File(requireNotNull(file.savedPath)).readBytes())
                }
                assertTrue(server.verifiedPeers.value.isEmpty())
            } finally {
                server.stop()
                root.deleteRecursively()
            }
        }
    }

    @Test
    fun serverRejectsTamperedSha256Packet(): Unit = runBlocking {
        val tempRoot = Files.createTempDirectory("crema-cloud-tamper").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = -1,
                deviceName = "PC-Server",
                deviceType = DeviceType.WINDOWS_CEMU,
                storageRoot = tempRoot.absolutePath
            )
            val port = server.state.value.port
            val client = HttpLocalClient()
            val badPayload = "hola".toByteArray(StandardCharsets.UTF_8)
            val badJson = JsonCodec.stringify(
                jsonObjectOf(
                    "packet_id" to "tamper-1",
                    "sender_name" to "Android",
                    "sender_device_type" to "android_cemu",
                    "message" to "tampered",
                    "payload_base64" to NetworkHelpers.encodeBase64(badPayload),
                    "payload_size_bytes" to badPayload.size,
                    "sha256" to "0000000000000000000000000000000000000000000000000000000000000000",
                    "sent_at" to NetworkHelpers.currentIsoUtc()
                )
            )
            val (code, _) = client.executeHttp(
                method = "POST",
                fullUrl = "http://127.0.0.1:$port/api/v1/test-packet",
                contentType = "application/json; charset=utf-8",
                body = badJson.toByteArray(StandardCharsets.UTF_8)
            )
            assertEquals(400, code)
            assertEquals(1, server.receivedPackets.value.size)
            assertEquals(false, server.receivedPackets.value[0].sha256Valid)
        } finally {
            server.stop()
            tempRoot.deleteRecursively()
        }
    }

    @Test
    fun storageProviderCrudOverHttp(): Unit = runBlocking {
        val tempRoot = Files.createTempDirectory("crema-cloud-storage").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = -1,
                deviceName = "PC-Storage",
                deviceType = DeviceType.WINDOWS_CEMU,
                storageRoot = tempRoot.absolutePath
            )
            val storage = HttpStorageProvider("127.0.0.1:${server.state.value.port}")
            val titleId = "00050000101C9400"
            val (zipPath, metaPath) = CremaProtocol.cloudSlotPaths(titleId, 1)

            assertEquals(emptyList(), storage.listTitles())

            val fakeZip = byteArrayOf(0x50, 0x4B, 0x03, 0x04, 1, 2, 3, 4)
            val fakeMeta = """{"schema_version":1,"slot":1}""".toByteArray(StandardCharsets.UTF_8)
            storage.uploadBytes(zipPath, fakeZip)
            storage.uploadBytes(metaPath, fakeMeta)

            assertEquals(listOf(titleId), storage.listTitles())
            assertEquals(listOf(1), storage.listSlots(titleId))
            assertContentEquals(fakeZip, storage.downloadBytes(zipPath))
            assertContentEquals(fakeMeta, storage.downloadBytes(metaPath))

            storage.deleteSlot(titleId, 1)
            assertNull(storage.downloadBytes(zipPath))
            assertEquals(emptyList(), storage.listSlots(titleId))

            assertFailsWith<IllegalArgumentException> {
                runBlocking {
                    storage.downloadBytes("WiiUCloudSync/v1/../../secret/save.zip")
                }
            }
        } finally {
            server.stop()
            tempRoot.deleteRecursively()
        }
    }

    @Test
    fun directedUdpDiscoversWiiUWithoutBroadcast(): Unit = runBlocking {
        val port = DatagramSocket(0).use { it.localPort }
        val root = Files.createTempDirectory("cream-direct-discovery").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(0, port, "Wii U", DeviceType.WIIU_APP, root.absolutePath)
            assertTrue(server.state.value.isRunning, server.state.value.lastError)
            val servers = HttpLocalClient().discoverServersByUdp(
                discoveryPort = port,
                timeoutMs = 500,
                broadcastAddresses = emptyList(),
                directAddresses = listOf("127.0.0.1")
            )
            assertEquals(DeviceType.WIIU_APP, servers.single().deviceType)
            assertEquals(server.state.value.port, servers.single().port)
            assertTrue(server.verifiedPeers.value.isEmpty())
        } finally {
            server.stop()
            root.deleteRecursively()
        }
    }

    @Test
    fun udpDiscoveryFindsRunningServer(): Unit = runBlocking {
        val freeUdpPort = DatagramSocket(0).use { it.localPort }
        val tempRoot = Files.createTempDirectory("crema-cloud-udp").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = freeUdpPort,
                deviceName = "Crema-Discovery-Node",
                deviceType = DeviceType.WINDOWS_CEMU,
                storageRoot = tempRoot.absolutePath
            )
            val client = HttpLocalClient()
            val found = client.discoverServersByUdp(discoveryPort = freeUdpPort, timeoutMs = 800)
            // On hosts without an active non-loopback broadcast interface this may be empty,
            // so if a response is received verify its metadata matches.
            for (item in found) {
                assertEquals("Crema-Discovery-Node", item.deviceName)
                assertEquals(server.state.value.port, item.port)
            }
        } finally {
            server.stop()
            tempRoot.deleteRecursively()
        }
    }

    @Test
    fun bidirectionalTemporaryFileAndImageTransfer(): Unit = runBlocking {
        val serverRoot = Files.createTempDirectory("crema-file-srv").toFile()
        val clientDownloads = Files.createTempDirectory("crema-file-cli").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = -1,
                deviceName = "PC-Host",
                deviceType = DeviceType.WINDOWS_CEMU,
                storageRoot = serverRoot.absolutePath
            )
            val baseUrl = "http://127.0.0.1:${server.state.value.port}"
            val transferClient = HttpTestTransferClient()

            // 1) Client -> Server image upload
            val fakePng = byteArrayOf(0x89.toByte(), 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3)
            val uploaded = transferClient.uploadFile(
                baseUrl = baseUrl,
                senderName = "Pixel",
                senderDeviceType = DeviceType.ANDROID_CEMU.wireValue,
                file = PickedTestFile("captura.png", "image/png", fakePng)
            )
            assertTrue(uploaded.sha256Valid)
            assertEquals(TransferDirection.SENT_TO_SERVER, uploaded.direction)
            val serverRecs = server.testTransferStore.receivedFiles.value
            assertEquals(1, serverRecs.size)
            assertEquals("captura.png", serverRecs[0].filename)
            val savedOnServer = java.io.File(serverRecs[0].savedPath!!)
            assertContentEquals(fakePng, savedOnServer.readBytes())

            // 2) Server -> Client file staging & download
            val sampleDoc = "archivo de prueba desde servidor".toByteArray(StandardCharsets.UTF_8)
            val staged = server.testTransferStore.stageFileForClients(
                PickedTestFile("nota.txt", "text/plain", sampleDoc)
            )
            val outbox = transferClient.listOutbox(baseUrl)
            assertEquals(1, outbox.size)
            assertEquals(staged.id, outbox[0].id)

            val downloaded = transferClient.downloadOutboxFile(
                baseUrl = baseUrl,
                item = outbox[0],
                targetDir = clientDownloads.absolutePath
            )
            assertTrue(downloaded.sha256Valid)
            assertEquals(TransferDirection.DOWNLOADED_FROM_SERVER, downloaded.direction)
            assertContentEquals(sampleDoc, java.io.File(downloaded.savedPath!!).readBytes())
        } finally {
            server.stop()
            serverRoot.deleteRecursively()
            clientDownloads.deleteRecursively()
        }
    }

    @Test
    fun androidHostPcClientBidirectionalTransfer(): Unit = runBlocking {
        val serverRoot = Files.createTempDirectory("crema-android-host-srv").toFile()
        val clientDownloads = Files.createTempDirectory("crema-pc-client-dl").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = -1,
                deviceName = "Pixel-Host",
                deviceType = DeviceType.ANDROID_CEMU,
                storageRoot = serverRoot.absolutePath
            )
            val baseUrl = "http://127.0.0.1:${server.state.value.port}"
            val transferClient = HttpTestTransferClient()

            // 1) PC (cliente) -> Celular (host): sube un archivo.
            val docBytes = "guardado desde la PC hacia el celular".toByteArray(StandardCharsets.UTF_8)
            val uploaded = transferClient.uploadFile(
                baseUrl = baseUrl,
                senderName = "PC-Cliente",
                senderDeviceType = DeviceType.WINDOWS_CEMU.wireValue,
                file = PickedTestFile("guardado.txt", "text/plain", docBytes)
            )
            assertTrue(uploaded.sha256Valid)
            assertEquals(TransferDirection.SENT_TO_SERVER, uploaded.direction)

            val serverRecs = server.testTransferStore.receivedFiles.value
            assertEquals(1, serverRecs.size)
            assertEquals("guardado.txt", serverRecs[0].filename)
            val savedOnPhone = java.io.File(serverRecs[0].savedPath!!)
            assertContentEquals(docBytes, savedOnPhone.readBytes())

            // 2) Celular (host) -> PC (cliente): comparte y el cliente descarga.
            val replyBytes = "respuesta desde el celular".toByteArray(StandardCharsets.UTF_8)
            val staged = server.testTransferStore.stageFileForClients(
                PickedTestFile("respuesta.txt", "text/plain", replyBytes)
            )
            val outbox = transferClient.listOutbox(baseUrl)
            assertEquals(1, outbox.size)
            assertEquals(staged.id, outbox[0].id)

            val downloaded = transferClient.downloadOutboxFile(
                baseUrl = baseUrl,
                item = outbox[0],
                targetDir = clientDownloads.absolutePath
            )
            assertTrue(downloaded.sha256Valid)
            assertEquals(TransferDirection.DOWNLOADED_FROM_SERVER, downloaded.direction)
            assertContentEquals(replyBytes, java.io.File(downloaded.savedPath!!).readBytes())
        } finally {
            server.stop()
            serverRoot.deleteRecursively()
            clientDownloads.deleteRecursively()
        }
    }

    @Test
    fun phonesExchangeFilesThroughOneServerAndSeparateSavesFromMultimedia(): Unit = runBlocking {
        val root = Files.createTempDirectory("cream-phone-lan")
        val server = EmbeddedLocalServer()
        try {
            server.start(0, -1, "Teléfono anfitrión", DeviceType.ANDROID_CEMU, root.resolve("host").toString())
            val baseUrl = "http://127.0.0.1:${server.state.value.port}"
            val connection = HttpLocalClient()
            val transfer = HttpTestTransferClient()
            assertEquals(DeviceType.ANDROID_CEMU, connection.ping(baseUrl).deviceType)
            assertTrue(connection.sendTestPacket(baseUrl, "Teléfono cliente", DeviceType.ANDROID_CEMU, "LAN", 64).verifiedSha256)
            assertTrue(transfer.checkMutualVerification(baseUrl).mutualVerified)
            assertEquals(DeviceType.ANDROID_CEMU, server.verifiedPeers.value.single().peerDeviceType)

            val media = byteArrayOf(12, 8, 42, 70)
            assertTrue(transfer.uploadFile(baseUrl, "Teléfono cliente", DeviceType.ANDROID_CEMU.wireValue,
                PickedTestFile("foto.png", "image/png", media)).sha256Valid)
            val receipt = server.testTransferStore.receivedFiles.value.single()
            assertEquals("Multimedia", receipt.storageCategory)
            assertEquals("Multimedia", java.io.File(requireNotNull(receipt.savedPath)).parentFile.name)
            assertContentEquals(media, java.io.File(receipt.savedPath).readBytes())

            val save = java.io.ByteArrayOutputStream().also { bytes ->
                java.util.zip.ZipOutputStream(bytes).use { zip ->
                    zip.putNextEntry(java.util.zip.ZipEntry("Juego/Perfil/mlc01/usr/save/00050000/1010ec00/user/80000001/save.bin"))
                    zip.write(media)
                }
            }.toByteArray()
            val staged = server.testTransferStore.stageFileForClients(PickedTestFile("slot.zip", "application/zip", save))
            val item = transfer.listOutbox(baseUrl).single()
            assertEquals(staged.id, item.id)
            val download = transfer.downloadOutboxFile(baseUrl, item, root.resolve("client").toString())
            assertEquals("Saves", download.storageCategory)
            assertEquals(LanSaveTree.MIME, item.mimeType)
            assertEquals("slot", item.filename)
            val game = java.io.File(requireNotNull(download.savedPath))
            val relativeSave = "Perfil/mlc01/usr/save/00050000/1010ec00/user/80000001/save.bin"
            assertTrue(game.isDirectory)
            assertContentEquals(media, game.resolve(relativeSave).readBytes())
            assertTrue(game.walkTopDown().none { it.extension == "zip" })

            server.testTransferStore.backupReceiptsRoot = root.resolve("received").toFile()
            // The resume protocol binds a transfer to the verified device.
            // Simulate the PC reconnecting and verifying its own name and type instead of
            // using the Android peer's authorized connection for a different sender.
            assertTrue(connection.ping(baseUrl).deviceType == DeviceType.ANDROID_CEMU)
            assertTrue(connection.sendTestPacket(baseUrl, "PC", DeviceType.WINDOWS_CEMU, "LAN", 64).verifiedSha256)
            val sentSave = transfer.uploadFile(baseUrl, "PC", DeviceType.WINDOWS_CEMU.wireValue,
                PickedTestFile("slot.zip", "application/zip", save))
            assertEquals(LanSaveTree.MIME, sentSave.mimeType)
            val receivedSave = server.testTransferStore.receivedFiles.value.first()
            val receivedGame = java.io.File(requireNotNull(receivedSave.savedPath))
            assertTrue(receivedGame.isDirectory)
            assertContentEquals(media, receivedGame.resolve(relativeSave).readBytes())
            assertTrue(receivedGame.walkTopDown().none { it.extension == "zip" })

            val damaged = LanSaveTree.forTransfer(PickedTestFile("slot.zip", "application/zip", save)).bytes
                .copyOfRange(0, sentSave.sizeBytes - 1)
            assertFailsWith<IllegalStateException> { LanSaveTree.decode(damaged) }
        } finally {
            server.stop()
            root.toFile().deleteRecursively()
        }
    }

    @Test
    fun verifiedWiiUAccountUploadCreatesAccountReceipt(): Unit = runBlocking {
        val root = Files.createTempDirectory("cream-lan-account").toFile()
        val server = EmbeddedLocalServer(TestTransferServerStore { _, _, _, _ ->
            error("Account archives must not be published to shared media.")
        })
        try {
            server.start(0, -1, "Android", DeviceType.ANDROID_CEMU, root.absolutePath)
            val receipts = root.resolve("receipts")
            server.testTransferStore.backupReceiptsRoot = receipts
            val url = "http://127.0.0.1:" + server.state.value.port
            HttpLocalClient().ping(url)
            HttpLocalClient().sendTestPacket(url,"Wii U",DeviceType.WIIU_APP,"Test",64)
            val archive = java.io.ByteArrayOutputStream().also { output ->
                java.util.zip.ZipOutputStream(output).use { zip ->
                    zip.putNextEntry(java.util.zip.ZipEntry("creamcloud-account.json"))
                    zip.write("""{"version":1,"type":"wiiu-account","accounts":[{"id":"80000001","name":"Prueba"}]}""".encodeToByteArray())
                    zip.closeEntry()
                    zip.putNextEntry(java.util.zip.ZipEntry("Perfil/mlc01/usr/save/system/act/80000001/account.dat"))
                    zip.write("synthetic-fixture".encodeToByteArray())
                    zip.closeEntry()
                }
            }.toByteArray()
            HttpTestTransferClient().uploadFile(url,"Wii U",DeviceType.WIIU_APP.wireValue,
                PickedTestFile("respaldo-sin-extension","application/octet-stream",archive))
            val received = server.testTransferStore.receivedFiles.value.single()
            assertEquals("Cuentas", received.storageCategory)
            val receipt = receipts.resolve(received.id)
            assertContentEquals(archive,receipt.resolve("backup.zip").readBytes())
            assertTrue(receipt.resolve("receipt.properties").readText().contains("games=0"))
            val staged = server.testTransferStore.stageFileForClients(
                PickedTestFile("generic.dat","application/octet-stream",archive))
            val inbox=root.resolve("downloader")
            val fetched=HttpTestTransferClient().downloadOutboxFile(url,staged,inbox.absolutePath)
            assertEquals("Cuentas",fetched.storageCategory)
            assertContentEquals(archive,java.io.File(requireNotNull(fetched.savedPath),"backup.zip").readBytes())
        } finally {
            server.stop()
            root.deleteRecursively()
        }
    }

    @Test
    fun serverCapsLargeImagePreviewMemory(): Unit = runBlocking {
        val serverRoot = Files.createTempDirectory("crema-file-preview").toFile()
        val server = EmbeddedLocalServer()
        try {
            server.start(
                port = 0,
                discoveryPort = -1,
                deviceName = "PC-Host",
                deviceType = DeviceType.WINDOWS_CEMU,
                storageRoot = serverRoot.absolutePath
            )
            val baseUrl = "http://127.0.0.1:${server.state.value.port}"
            val transferClient = HttpTestTransferClient()

            val bigImage = ByteArray(6 * 1024 * 1024) { 0x42 } // imagen > límite de preview
            val uploaded = transferClient.uploadFile(
                baseUrl = baseUrl,
                senderName = "Pixel",
                senderDeviceType = DeviceType.ANDROID_CEMU.wireValue,
                file = PickedTestFile("grande.png", "image/png", bigImage)
            )
            assertTrue(uploaded.sha256Valid)
            // En el cliente tampoco se retiene el preview completo en memoria.
            assertNull(uploaded.previewBytes)

            val serverRecs = server.testTransferStore.receivedFiles.value
            assertEquals(1, serverRecs.size)
            assertEquals("grande.png", serverRecs[0].filename)
            // El servidor ya no guarda bytes de preview para imágenes grandes.
            assertNull(serverRecs[0].previewBytes)
            // Pero sigue guardando el archivo completo en disco.
            val saved = java.io.File(serverRecs[0].savedPath!!)
            assertTrue(saved.exists())
            assertEquals(bigImage.size.toLong(), saved.length())
        } finally {
            server.stop()
            serverRoot.deleteRecursively()
        }
    }
}
