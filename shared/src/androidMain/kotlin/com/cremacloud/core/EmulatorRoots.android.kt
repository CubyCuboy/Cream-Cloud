package com.cremacloud.core

// Both ports expose their data directory via DocumentsProvider. An arbitrary
// shared folder is eligible only after the user assigns it to this emulator.
internal val WiiUEmulator.androidPackage: String
    get() = when (this) {
        WiiUEmulator.CEMU -> "info.cemu.cemu"
        WiiUEmulator.FRACTAL -> "dev.dfd.fractal"
    }

internal fun emulatorForProvider(authority: String?): WiiUEmulator? =
    WiiUEmulator.entries.singleOrNull { authority == "${it.androidPackage}.provider" }

internal fun WiiUEmulator.acceptsTree(
    authority: String?, documentId: String, read: Boolean, write: Boolean, explicit: Boolean
): Boolean {
    if (authority.isNullOrBlank() || documentId.isBlank() || !read || !write) return false
    val owner = emulatorForProvider(authority)
    if (owner != null) return owner == this && (documentId == "root/" || documentId == "root/mlc01")
    if (!explicit) return false
    // ExternalStorageProvider may also point at a removable volume.
    if (authority == "com.android.externalstorage.documents") {
        val path = documentId.substringAfter(':').trim('/')
        if (path.isBlank() || path.split('/').any { it == "." || it == ".." }) return false
        if (path.startsWith("Android/data/", true) || path.equals("Android/data", true)) return false
    }
    return true
}
