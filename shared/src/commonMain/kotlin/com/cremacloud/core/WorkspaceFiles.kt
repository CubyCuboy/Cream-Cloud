package com.cremacloud.core

import androidx.compose.ui.graphics.ImageBitmap
import com.cremacloud.testtransfer.TransferredFileRecord
import kotlin.math.roundToInt

internal enum class WorkspaceMediaKind { IMAGE, VIDEO, AUDIO, OTHER }
internal fun mediaKind(name:String,mime:String):WorkspaceMediaKind {
    val suffix=name.substringAfterLast('.', "").lowercase()
    return when {
        mime.startsWith("image/",true) || suffix in setOf("png","jpg","jpeg","webp","gif","bmp") -> WorkspaceMediaKind.IMAGE
        mime.startsWith("video/",true) || suffix in setOf("mp4","m4v","mkv","mov","avi","webm","3gp") -> WorkspaceMediaKind.VIDEO
        mime.startsWith("audio/",true) || suffix in setOf("mp3","m4a","wav","ogg","opus","flac","aac","wma") -> WorkspaceMediaKind.AUDIO
        else -> WorkspaceMediaKind.OTHER
    }
}

/** The file explorer never installs or executes a received program. */
internal fun safeWorkspaceOpen(name:String):Boolean =
    name.trimEnd(' ','.').substringAfterLast('.', "").lowercase() !in setOf("exe","msi","bat","cmd","ps1","vbs","js","jse","lnk","scr","com","reg","hta","jar","apk","appx","msix","wsf","sh","url","website","cpl","msc","pif","sys","dll","vbe","appinstaller","desktop","command")

internal data class WorkspaceFileEntry(
    val id: String, val name: String, val directory: Boolean,
    val size: Long?, val modified: String?, val mime:String="application/octet-stream",
    val location: String?=null
) {
    val media get()=if(directory) WorkspaceMediaKind.OTHER else mediaKind(name,mime)
}
internal data class WorkspaceDirectory(
    val entries:List<WorkspaceFileEntry> = emptyList(),
    val accessible:Boolean=true,
    val truncated:Boolean=false
)
internal fun TransferredFileRecord.asWorkspaceFile()=WorkspaceFileEntry(
    id,filename,false,sizeBytes.toLong().coerceAtLeast(0),receivedAtUtc ?: sentAtUtc ?: timestamp,mimeType,savedPath
)

internal fun mediaCarousel(entries:List<WorkspaceFileEntry>, chosen:WorkspaceFileEntry): Pair<List<WorkspaceFileEntry>,Int>? {
    if(chosen.directory || !safeWorkspaceOpen(chosen.name) || chosen.media==WorkspaceMediaKind.OTHER || chosen.location==null) return null
    val files=entries.filter { !it.directory&&safeWorkspaceOpen(it.name)&&it.media!=WorkspaceMediaKind.OTHER&&it.location!=null }.distinctBy { it.id }
    val index=files.indexOfFirst{it.id==chosen.id}
    return if(index>=0) files.toList() to index else null
}

/** Unknown or bounded scan result is never silently shown as zero. */
internal fun workspaceByteSize(bytes:Long?):String {
    if(bytes==null||bytes<0L)return tr("workspace_size_unknown")
    val units=listOf("B","KB","MB","GB","TB")
    var value=bytes.toDouble();var unit=0
    while(value>=1000.0 && unit<units.lastIndex){value/=1000.0;unit++}
    if(unit==0)return "$bytes B"
    val decimal=(value*10).roundToInt()
    return "${decimal/10}.${decimal%10} ${units[unit]}"
}

/** Only the previously authorized app workspace, and child IDs returned from it. */
internal expect suspend fun listWorkspaceDirectory(path:List<String>):WorkspaceDirectory
internal expect suspend fun loadWorkspaceImage(entry:WorkspaceFileEntry):ImageBitmap?
