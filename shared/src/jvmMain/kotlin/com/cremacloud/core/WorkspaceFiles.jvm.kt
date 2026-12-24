package com.cremacloud.core

import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.toComposeImageBitmap
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.jetbrains.skia.Image
import java.io.File
import java.io.ByteArrayOutputStream
import java.nio.file.Files
import java.time.Instant
import javax.imageio.ImageIO

/** Reject hidden/configured metadata, untrusted path components, and links outside workspace. */
internal fun safeWorkspaceChild(root:File,parent:File,name:String):File? {
    if(name.isBlank()||name.startsWith(".")||name.contains('/')||name.contains('\\')||name.contains(':'))return null
    val child=File(parent,name)
    return runCatching{
        if(!child.exists()||Files.isSymbolicLink(child.toPath())) null
        else child.canonicalFile.takeIf { it.parentFile==parent.canonicalFile && it.toPath().startsWith(root.canonicalFile.toPath()) }
    }.getOrNull()
}
private class DirectoryBudget(var remaining:Int=1200) {
    fun total(root:File,dir:File,depth:Int=0):Long? {
        if(depth>=16||remaining<=0)return null
        var bytes=0L
        val children=dir.listFiles()?:return null
        for(f in children){
            if(--remaining<0)return null
            val child=safeWorkspaceChild(root,dir,f.name)?:return null
            val amount=when{child.isDirectory->total(root,child,depth+1)?:return null;child.isFile->child.length();else->return null}
            if(amount<0||Long.MAX_VALUE-bytes<amount)return null
            bytes+=amount
        }
        return bytes
    }
}
internal actual suspend fun listWorkspaceDirectory(path:List<String>):WorkspaceDirectory=withContext(Dispatchers.IO) {
    try {
        val root=firstRunStoragePath()?.let(::File)?.canonicalFile?.takeIf { it.isDirectory }
            ?:return@withContext WorkspaceDirectory(accessible=false)
        var folder=root
        for(name in path){
            if(folder==root&&name.equals("Debug",true))return@withContext WorkspaceDirectory(accessible=false)
            folder=safeWorkspaceChild(root,folder,name)?.takeIf { it.isDirectory }
                ?:return@withContext WorkspaceDirectory(accessible=false)
        }
        val raw=folder.listFiles()?:return@withContext WorkspaceDirectory(accessible=false)
        val budget=DirectoryBudget()
        val entries=raw.asSequence().filterNot { folder==root&&it.name.equals("Debug",true) }.mapNotNull { entry ->
            safeWorkspaceChild(root,folder,entry.name)?.takeIf { it.isDirectory||it.isFile }
        }.sortedWith(compareBy<File>{!it.isDirectory}.thenBy{it.name.lowercase()}).take(4000).map{entry->
            val type=if(entry.isDirectory) "inode/directory" else (Files.probeContentType(entry.toPath())?:"application/octet-stream")
            WorkspaceFileEntry(entry.name,entry.name,entry.isDirectory,
                if(entry.isDirectory) budget.total(root,entry) else entry.length(),
                entry.lastModified().takeIf{it>0}?.let { Instant.ofEpochMilli(it).toString() },type,
                entry.absolutePath.takeUnless { entry.isDirectory })
        }.toList()
        WorkspaceDirectory(entries,truncated=raw.size>4000)
    } catch(e:Exception) { WorkspaceDirectory(accessible=false) }
}
internal actual suspend fun loadWorkspaceImage(entry:WorkspaceFileEntry):ImageBitmap?=withContext(Dispatchers.IO) {
    val path=entry.location?:return@withContext null
    if(entry.media!=WorkspaceMediaKind.IMAGE)return@withContext null
    runCatching{
        val file=File(path).takeIf{it.isFile}?:return@runCatching null
        ImageIO.createImageInputStream(file)?.use{stream->
            val readers=ImageIO.getImageReaders(stream)
            if(!readers.hasNext())return@use null
            val reader=readers.next()
            try {
                reader.input=stream
                val width=reader.getWidth(0);val height=reader.getHeight(0)
                if(width<=0||height<=0||width>65536||height>65536||width.toLong()*height>80_000_000L)return@use null
                val sample=maxOf(1,(width+1599)/1600,(height+1599)/1600)
                val params=reader.defaultReadParam.apply{setSourceSubsampling(sample,sample,0,0)}
                val image=reader.read(0,params)?:return@use null
                val bytes=ByteArrayOutputStream().use{out->if(ImageIO.write(image,"png",out))out.toByteArray() else null}
                bytes?.let{Image.makeFromEncoded(it).toComposeImageBitmap()}
            } finally { reader.dispose() }
        }
    }.getOrNull()
}
