package com.cremacloud.core

import android.graphics.Bitmap
import android.graphics.Canvas
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap

import android.content.ContentResolver
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document

internal actual fun chooseCemuFolder(onResult: (String?) -> Unit) {
    CremaStorageFolderBridge.request { value, _ ->
        val resolver = CremaAndroidContext.appContext()?.contentResolver
        if (value != null && resolver != null) runCatching {
            resolver.takePersistableUriPermission(
                Uri.parse(value), Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION
            )
        }
        onResult(value)
    }
}

internal actual fun resolveCemuEntry(path: String, emulator: WiiUEmulator): CemuEntry? {
    val context = CremaAndroidContext.appContext() ?: return null
    val resolver = context.contentResolver
    val tree = Uri.parse(path)
    val help = tr("android_cemu_pick_folder", emulator.label)
    check(tree.scheme == ContentResolver.SCHEME_CONTENT && DocumentsContract.isTreeUri(tree)) { help }
    val id = DocumentsContract.getTreeDocumentId(tree)
    val grant = resolver.persistedUriPermissions.singleOrNull { it.uri == tree }
    check(emulator.acceptsTree(tree.authority, id, grant?.isReadPermission == true,
        grant?.isWritePermission == true, explicit = true)) {
        val owner = emulatorForProvider(tree.authority)
        if (owner != null && owner != emulator) tr("android_cemu_folder_owner", owner.label, help)
        else tr("android_cemu_persistent_access", help)
    }
    if (emulatorForProvider(tree.authority) != null) {
        check(context.packageManager.resolveContentProvider(checkNotNull(tree.authority), 0)?.packageName ==
            emulator.androidPackage) { tr("android_cemu_provider_unconfirmed", emulator.label, help) }
    }
    val root = DocumentsContract.buildDocumentUriUsingTree(tree, id)
    return DocumentCemuEntry(resolver, tree, root, id.substringAfterLast(':').substringAfterLast('/')
        .ifBlank { emulator.label }, true)
}

internal actual fun emulatorOptions() = WiiUEmulator.entries.toList()

internal actual fun isEmulatorInstalled(emulator: WiiUEmulator): Boolean {
    val context = CremaAndroidContext.appContext() ?: return false
    return runCatching { context.packageManager.getApplicationInfo(emulator.androidPackage, 0).enabled }
        .getOrDefault(false)
}

internal actual fun emulatorAppIcon(emulator: WiiUEmulator, install: CemuInstall?): ImageBitmap? {
    val context = CremaAndroidContext.appContext() ?: return null
    return runCatching {
        val icon = context.packageManager.getApplicationIcon(emulator.androidPackage)
        val bitmap = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
        icon.setBounds(0, 0, bitmap.width, bitmap.height)
        icon.draw(Canvas(bitmap))
        bitmap.asImageBitmap()
    }.getOrNull()
}

internal actual fun cemuCandidates(emulator: WiiUEmulator): List<String> {
    val resolver = CremaAndroidContext.appContext()?.contentResolver ?: return emptyList()
    return resolver.persistedUriPermissions.mapNotNull { grant ->
        val tree = grant.uri
        if (!DocumentsContract.isTreeUri(tree)) return@mapNotNull null
        val id = DocumentsContract.getTreeDocumentId(tree)
        tree.toString().takeIf { emulator.acceptsTree(tree.authority, id,
            grant.isReadPermission, grant.isWritePermission, explicit = false) }
    }.sortedBy { DocumentsContract.getTreeDocumentId(Uri.parse(it)).length }
}

// Android restricts visibility into another app's running processes.
internal actual fun onlineCacheRoot(): java.io.File? = CremaAndroidContext.appContext()?.cacheDir?.resolve("online")

internal actual fun isCemuRunning(): Boolean = false

private class DocumentCemuEntry(
    private val resolver: ContentResolver,
    private val tree: Uri,
    private val document: Uri,
    override val name: String,
    override val directory: Boolean,
    private val parent: DocumentCemuEntry? = null
) : CemuEntry {
    private val id = DocumentsContract.getDocumentId(document)
    // A grant for the parent and one for mlc01 can refer to the very same MLC.
    // Keep the provider in the key because both emulator roots use root/mlc01.
    override val storageId: String get() = DocumentsContract.buildDocumentUri(checkNotNull(tree.authority), id).toString()
    override val location: String get() = emulatorForProvider(tree.authority)?.let {
        "${it.label}/${id.removePrefix("root/")}"
    } ?: id

    override fun children(): List<CemuEntry> {
        if (!directory) return emptyList()
        val uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id)
        val fields = arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE)
        return checkNotNull(resolver.query(uri, fields, null, null, null)) {
            tr("android_cemu_read_failed", location)
        }.use { cursor ->
            check(!cursor.extras.getBoolean(DocumentsContract.EXTRA_LOADING) &&
                cursor.extras.getString(DocumentsContract.EXTRA_ERROR) == null) {
                tr("android_cemu_partial_list", location)
            }
            val seen = hashSetOf<String>()
            buildList {
                while (cursor.moveToNext()) {
                    val childId = checkNotNull(cursor.getString(0))
                    val childName = checkNotNull(cursor.getString(1))
                    check(childId != id && seen.add(childId) && validName(childName)) {
                        tr("android_cemu_invalid_entries", location)
                    }
                    if (emulatorForProvider(tree.authority) != null) {
                        check(childId == "${id.trimEnd('/')}/$childName") { tr("android_cemu_unexpected_path", location) }
                    }
                    add(DocumentCemuEntry(resolver, tree, DocumentsContract.buildDocumentUriUsingTree(tree, childId),
                        childName, cursor.getString(2) == Document.MIME_TYPE_DIR, this@DocumentCemuEntry))
                }
            }
        }
    }

    private fun validName(value: String) = value.isNotBlank() && value != "." && value != ".." &&
        value.none { it == '/' || it == '\\' || it == '\u0000' }

    override fun child(name: String): CemuEntry? {
        require(validName(name))
        val matches = children().filter { it.name.equals(name, true) }
        check(matches.size <= 1) { tr("android_cemu_duplicate_entry", name, location) }
        return matches.singleOrNull()
    }

    override fun input() = checkNotNull(resolver.openInputStream(document))
    override fun output() = checkNotNull(resolver.openOutputStream(document, "wt"))
    override fun create(name: String, directory: Boolean): CemuEntry {
        check(child(name) == null) { tr("android_cemu_exists", name) }
        val mime = if (directory) Document.MIME_TYPE_DIR else "application/octet-stream"
        val created = checkNotNull(DocumentsContract.createDocument(resolver, document, mime, name)) {
            tr("android_cemu_create_failed", name, location)
        }
        val result = checkNotNull(child(name)) { tr("android_cemu_renamed_unexpected", name) }
        check(result.directory == directory && result.name == name &&
            result.storageId == DocumentsContract.buildDocumentUri(checkNotNull(tree.authority),
                DocumentsContract.getDocumentId(created)).toString()) { tr("android_cemu_confirm_failed", name, location) }
        return result
    }

    override fun rename(name: String) {
        check(checkNotNull(parent).child(name) == null) { tr("android_cemu_destination_changed") }
        checkNotNull(DocumentsContract.renameDocument(resolver, document, name)) {
            tr("android_cemu_rename_failed")
        }
    }

    override fun delete() {
        check(parent != null && DocumentsContract.deleteDocument(resolver, document)) { tr("android_cemu_delete_failed", location) }
    }
}
