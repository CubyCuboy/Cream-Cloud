package com.cremacloud.testtransfer

import com.cremacloud.core.JsonCodec
import com.cremacloud.core.JsonValue
import com.cremacloud.core.getPlatformInfo
import com.cremacloud.core.jsonObjectOf
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption.ATOMIC_MOVE
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

internal actual object TransferHistory {
    private val store by lazy {
        TransferHistoryStore(File(getPlatformInfo().defaultStorageRoot, "transfer-history.json"))
    }
    private val migration = Mutex()
    actual val records get() = store.records

    actual suspend fun restore(scanLegacy: suspend () -> List<TransferredFileRecord>) = withContext(Dispatchers.IO) {
        migration.withLock {
            if (store.needsMigration()) store.saveMigration(scanLegacy())
        }
    }

    actual suspend fun record(record: TransferredFileRecord) = withContext(Dispatchers.IO) {
        store.record(record)
    }

    fun recordOnServer(record: TransferredFileRecord) = store.record(record)
}

internal class TransferHistoryStore(private val file: File) {
    private val state = MutableStateFlow<List<TransferredFileRecord>>(emptyList())
    val records = state.asStateFlow()
    private var loaded = false
    private var migrated = false

    @Synchronized
    fun needsMigration(): Boolean {
        load()
        return !migrated
    }

    @Synchronized
    fun saveMigration(entries: List<TransferredFileRecord>) {
        load()
        if (migrated) return
        val paths = state.value.mapNotNull { it.savedPath }.toSet()
        update(state.value + entries.filterNot { it.savedPath in paths })
        migrated = save(true)
    }

    @Synchronized
    fun record(entry: TransferredFileRecord) {
        load()
        update(listOf(entry) + state.value)
        save(migrated)
    }

    private fun load() {
        if (loaded) return
        val json = runCatching { JsonCodec.parseObject(file.readText()) }.getOrNull()
        migrated = json?.boolOrNull("migrated") == true
        update(json?.arrayOrNull("records")?.items.orEmpty().mapNotNull {
            runCatching { decode(it as JsonValue.Obj) }.getOrNull()
        })
        loaded = true
    }

    private fun update(entries: List<TransferredFileRecord>) {
        state.value = entries.distinctBy { it.id }.sortedByDescending { it.timestamp }
            .map { it.copy(previewBytes = null) }
    }

    private fun save(migrated: Boolean): Boolean {
        return try {
            val directory = file.absoluteFile.parentFile ?: return false
            if (!directory.isDirectory && !directory.mkdirs()) return false
            val temporary = Files.createTempFile(directory.toPath(), ".transfers-", ".tmp")
            try {
                temporary.toFile().writeText(JsonCodec.stringify(jsonObjectOf(
                    "migrated" to migrated, "records" to state.value.map(::encode)
                )))
                Files.move(temporary, file.toPath(), REPLACE_EXISTING, ATOMIC_MOVE)
                true
            } finally {
                Files.deleteIfExists(temporary)
            }
        } catch (_: IOException) {
            false
        } catch (_: SecurityException) {
            false
        }
    }

    private fun encode(entry: TransferredFileRecord) = jsonObjectOf(
        "id" to entry.id, "name" to entry.filename, "mime" to entry.mimeType,
        "size" to entry.sizeBytes, "sha256" to entry.sha256, "verified" to entry.sha256Valid,
        "direction" to entry.direction.name, "peer" to entry.peerName, "path" to entry.savedPath,
        "timestamp" to entry.timestamp, "deviceType" to entry.peerDeviceType,
        "deviceName" to entry.peerDeviceName, "transport" to entry.transport?.name,
        "category" to entry.storageCategory, "receipt_key" to entry.remoteReceiptKey,
        "sent_at" to entry.sentAtUtc, "received_at" to entry.receivedAtUtc, "elapsed_ms" to entry.elapsedMillis
    )

    private fun decode(obj: JsonValue.Obj) = TransferredFileRecord(
        id = obj.string("id"), filename = obj.string("name"), mimeType = obj.string("mime"),
        sizeBytes = obj.int("size"), sha256 = obj.string("sha256"), sha256Valid = obj.boolOrNull("verified") == true,
        direction = TransferDirection.valueOf(obj.string("direction")), peerName = obj.string("peer"),
        savedPath = obj.stringOrNull("path"), previewBytes = null, timestamp = obj.string("timestamp"),
        peerDeviceType = obj.stringOrNull("deviceType"), peerDeviceName = obj.stringOrNull("deviceName"),
        transport = obj.stringOrNull("transport")?.let { PeerTransport.valueOf(it) },
        storageCategory = obj.stringOrNull("category"),remoteReceiptKey=obj.stringOrNull("receipt_key"),
        sentAtUtc=obj.stringOrNull("sent_at"),receivedAtUtc=obj.stringOrNull("received_at"),
        elapsedMillis=obj.longOrNull("elapsed_ms")?.takeIf { it>=0 }
    )
}
