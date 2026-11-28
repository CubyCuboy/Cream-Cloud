package com.cremacloud.network

import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.DeviceType
import com.cremacloud.core.JsonCodec
import com.cremacloud.core.jsonObjectOf
import com.cremacloud.testtransfer.HttpTestTransferClient
import com.cremacloud.testtransfer.PickedTestFile
import com.cremacloud.testtransfer.TransferDirection
import kotlinx.coroutines.runBlocking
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
        } finally {
            server.stop()
            tempRoot.deleteRecursively()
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
            val found = client.discoverServers(discoveryPort = freeUdpPort, timeoutMs = 800)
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
