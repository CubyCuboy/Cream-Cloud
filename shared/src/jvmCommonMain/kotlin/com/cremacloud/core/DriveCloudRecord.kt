package com.cremacloud.core

import java.time.Instant

/** The v1 record is shared with native Wii U (UTF-8 JSON inside the reserved TXT). */
internal const val DRIVE_RECORD_LIMIT = 8192
internal fun reservedDriveRecord(name: String) = name.equals(DRIVE_PRIVATE_METADATA, ignoreCase = true)

internal data class DriveCloudRecord(
    val kind: String? = null,
    val titleId: String? = null,
    val uploadedFrom: String? = null,
    val uploadedAt: String? = null,
    val updatedFrom: String? = null,
    val updatedAt: String? = null,
    val sizeBytes: Long? = null,
    val miiAvatar: DriveMiiAvatar? = null
) {
    fun properties(): Map<String, String> = buildMap {
        kind?.let { put("kind", it) }
        titleId?.let { put("titleId", it) }
        uploadedFrom?.let { put("uploadedFrom", it) }
        uploadedAt?.let { put("uploadedAt", it) }
        updatedFrom?.let { put("updatedFrom", it) }
        updatedAt?.let { put("updatedAt", it) }
        sizeBytes?.let { put("sizeBytes", it.toString()) }
    }

    /** Prefer trusted application properties; fill absent fields with the v1 TXT.
     * If two recognized records differ on revision, use the actual newest timestamp. */
    fun withFallback(other: DriveCloudRecord): DriveCloudRecord {
        val newer = instant(other.updatedAt)?.let { candidate ->
            instant(updatedAt)?.let { candidate > it } ?: true
        } ?: false
        return copy(
            kind = kind ?: other.kind,
            titleId = titleId ?: other.titleId,
            uploadedFrom = uploadedFrom ?: other.uploadedFrom,
            uploadedAt = uploadedAt ?: other.uploadedAt,
            updatedAt = if (newer) other.updatedAt else updatedAt ?: other.updatedAt,
            updatedFrom = if (newer) other.updatedFrom else if (updatedAt != null) updatedFrom ?: other.updatedFrom.takeIf {
                instant(updatedAt) == instant(other.updatedAt)
            } else other.updatedFrom,
            sizeBytes = if (newer) other.sizeBytes ?: sizeBytes else sizeBytes ?: other.sizeBytes,
            miiAvatar = if ((kind ?: other.kind) == "account") other.miiAvatar ?: miiAvatar else null
        )
    }

    companion object {
        private fun instant(value: String?): Instant? = value?.let { runCatching { Instant.parse(it) }.getOrNull() }
        private fun safeText(text: String?) = text?.takeIf { it.isNotBlank() && it.length <= 128 && it.none(Char::isISOControl) }
        private fun safeTime(text: String?) = text?.takeIf { it.length <= 40 && instant(it) != null }

        fun parseDetails(details: JsonValue.Obj?): DriveCloudRecord {
            fun text(key: String) = details?.stringOrNull(key)
            val rawSize = details?.entries?.get("sizeBytes")
            val size = when (rawSize) {
                is JsonValue.Str -> rawSize.value.toLongOrNull()
                is JsonValue.Num -> rawSize.raw.toLongOrNull()
                else -> null
            }?.takeIf { it >= 0 }
            return DriveCloudRecord(
                kind = text("kind")?.takeIf { it in setOf("folder", "save", "account", "pending") },
                titleId = text("titleId")?.takeIf { it.matches(Regex("[0-9a-fA-F]{16}")) },
                uploadedFrom = safeText(text("uploadedFrom")),
                uploadedAt = safeTime(text("uploadedAt")),
                updatedFrom = safeText(text("updatedFrom")),
                updatedAt = safeTime(text("updatedAt")),
                sizeBytes = size,
                miiAvatar = if(text("kind") == "account" && text("miiAvatarFormat") == "rgba32-v1")
                    validatedDriveMii(text("miiAvatarProfile"),text("miiAvatarData"),text("miiAvatarSha256"))?.let {
                        withHighDriveMii(it,details?.objOrNull("miiAvatarHigh"))
                    } else null
            )
        }

        fun decode(bytes: ByteArray): DriveCloudRecord? {
            if (bytes.isEmpty() || bytes.size > DRIVE_RECORD_LIMIT) return null
            return runCatching {
                // A record is flat. Reject excessive nested structures before the unbounded legacy JSON parser.
                val text = bytes.decodeToString(throwOnInvalidSequence = true).removePrefix("\uFEFF")
                var level = 0
                var quoted = false
                var escaped = false
                for (c in text) {
                    if (quoted) {
                        if (escaped) escaped = false
                        else if (c == '\\') escaped = true
                        else if (c == '"') quoted = false
                    } else when (c) {
                        '"' -> quoted = true
                        '{', '[' -> { if (++level > 6) return null }
                        '}', ']' -> { if (--level < 0) return null }
                    }
                }
                if (level != 0 || quoted) return null
                val root = JsonCodec.parseObject(text)
                if ((root.entries["schema"] as? JsonValue.Num)?.raw != "1") null
                else root.objOrNull("details")?.let(::parseDetails)
            }.getOrNull()
        }

        fun encode(properties: Map<String, String>, avatar: DriveMiiAvatar? = null): ByteArray {
            val mii = avatar?.takeIf { properties["kind"] == "account" }
                ?.let { validatedDriveMii(it.profileId,it.rgbaBase64,it.sha256) }
            val details = properties + if(mii == null) emptyMap() else mapOf(
                "miiAvatarFormat" to "rgba32-v1", "miiAvatarProfile" to mii.profileId,
                "miiAvatarData" to mii.rgbaBase64, "miiAvatarSha256" to mii.sha256)
            return JsonCodec.stringify(jsonObjectOf("schema" to 1, "details" to details)).encodeToByteArray()
                .also { require(it.size <= DRIVE_RECORD_LIMIT) }
        }
    }
}

internal fun DriveFile.cloudRecord() = DriveCloudRecord(kind,titleId,uploadedFrom,uploadedAt,updatedFrom,updatedAt,sizeBytes,miiAvatar)
internal fun DriveFile.withCloudRecord(marker: DriveCloudRecord): DriveFile {
    val record = cloudRecord().withFallback(marker)
    return copy(kind = record.kind, titleId = record.titleId, uploadedFrom = record.uploadedFrom,
        uploadedAt = record.uploadedAt, updatedFrom = record.updatedFrom, updatedAt = record.updatedAt,
        sizeBytes = if (isFolder) record.sizeBytes else sizeBytes ?: record.sizeBytes, miiAvatar = record.miiAvatar)
}
