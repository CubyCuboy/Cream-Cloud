package com.cremacloud.testtransfer

import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

class TransferHistoryStoreTest {
    @Test
    fun restoresLocalAndDriveTransfersWithoutRepeatingMigration() {
        val directory = Files.createTempDirectory("cream-transfer-history").toFile()
        try {
            val file = directory.resolve("history.json")
            val store = TransferHistoryStore(file)
            assertTrue(store.needsMigration())
            val received = entry("lan", PeerTransport.LAN, TransferDirection.RECEIVED_FROM_CLIENT)
                .copy(sentAtUtc="2026-12-07T11:59:55Z",receivedAtUtc="2026-12-07T12:00:00Z",elapsedMillis=5_040,remoteReceiptKey="fixture-receipt")
            val sent = entry("drive", PeerTransport.DRIVE, TransferDirection.SENT_TO_SERVER)
            store.record(received)
            store.saveMigration(listOf(received.copy(id = "legacy-duplicate")))
            store.record(sent)

            val reopened = TransferHistoryStore(file)
            assertFalse(reopened.needsMigration())
            val restored = reopened.records.value.associateBy { it.id }
            assertEquals(setOf("lan", "drive"), restored.keys)
            assertEquals(received.savedPath, restored["lan"]?.savedPath)
            assertEquals(TransferDirection.RECEIVED_FROM_CLIENT, restored["lan"]?.direction)
            assertEquals(PeerTransport.DRIVE, restored["drive"]?.transport)
            assertEquals(TransferDirection.SENT_TO_SERVER, restored["drive"]?.direction)
            assertEquals(received.sentAtUtc,restored["lan"]?.sentAtUtc)
            assertEquals(received.receivedAtUtc,restored["lan"]?.receivedAtUtc)
            assertEquals(5040L,restored["lan"]?.elapsedMillis)
            assertEquals(received.remoteReceiptKey,restored["lan"]?.remoteReceiptKey)
            assertNull(restored["lan"]?.previewBytes)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun updatesStagedTransferWhenADeviceDownloadsIt() {
        val directory = Files.createTempDirectory("cream-transfer-history").toFile()
        try {
            val file = directory.resolve("history.json")
            val store = TransferHistoryStore(file)
            store.saveMigration(emptyList())
            val staged = entry("shared", PeerTransport.LAN, TransferDirection.STAGED_ON_SERVER)
            store.record(staged)
            store.record(staged.copy(direction = TransferDirection.SENT_TO_SERVER, transport = PeerTransport.USB))

            val reopened = TransferHistoryStore(file)
            assertFalse(reopened.needsMigration())
            val record = reopened.records.value.single()
            assertEquals(TransferDirection.SENT_TO_SERVER, record.direction)
            assertEquals(PeerTransport.USB, record.transport)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test fun restartUsesTheSameRemoteOperationAndVerifiedBoundary(){
        val dir=Files.createTempDirectory("cream-checkpoint").toFile()
        try{
            val key="a".repeat(64);val store=UploadCheckpointStore(dir)
            val start="2026-12-07T12:00:00Z";val total=ResumeUploadStore.BLOCK+42
            val mark=store.open(key,total,start)
            store.write(key,mark.copy(offset=ResumeUploadStore.BLOCK))
            val resumed=UploadCheckpointStore(dir).open(key,total,"2026-12-08T00:00:00Z")
            assertEquals(mark.copy(offset=ResumeUploadStore.BLOCK),resumed)
            store.finish(key);assertFalse(mark.id==store.open(key,total,start).id)
        }finally{dir.deleteRecursively()}
    }
    private fun entry(id: String, transport: PeerTransport, direction: TransferDirection) = TransferredFileRecord(
        id = id, filename = "$id.png", mimeType = "image/png", sizeBytes = 32,
        sha256 = "test-hash", sha256Valid = true, direction = direction, peerName = "test",
        savedPath = "file-$id.png", previewBytes = byteArrayOf(1), timestamp = "2026-12-07T12:00:00Z",
        transport = transport, storageCategory = "Multimedia"
    )
}
