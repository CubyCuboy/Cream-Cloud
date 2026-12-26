package com.cremacloud.core

import android.content.Context
import android.graphics.BitmapFactory
import android.media.MediaMetadataRetriever
import android.net.Uri
import android.provider.DocumentsContract
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File
import java.time.Instant

private data class DocumentEntry(val id:String,val name:String,val mime:String,val size:Long?,val time:Long?) {
    val directory get()=mime==DocumentsContract.Document.MIME_TYPE_DIR
}
private fun descendants(ctx:Context,tree:Uri,parent:String,limit:Int=4001):List<DocumentEntry>? {
    val projection=arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID,DocumentsContract.Document.COLUMN_DISPLAY_NAME,DocumentsContract.Document.COLUMN_MIME_TYPE,DocumentsContract.Document.COLUMN_SIZE,DocumentsContract.Document.COLUMN_LAST_MODIFIED)
    val uri=DocumentsContract.buildChildDocumentsUriUsingTree(tree,parent)
    return ctx.contentResolver.query(uri,projection,null,null,null)?.use{ c->
        buildList{
            while(size<limit&&c.moveToNext()){
                val id=c.getString(0)?:continue
                val name=c.getString(1)?:continue
                if(name.startsWith(".")||name.isBlank())continue
                add(DocumentEntry(id,name,c.getString(2)?:"application/octet-stream",
                    if(c.isNull(3))null else c.getLong(3).takeIf{it>=0},
                    if(c.isNull(4))null else c.getLong(4).takeIf{it>0}))
            }
        }
    }
}
private class DocumentBudget(var remaining:Int=400) {
    fun total(ctx:Context,tree:Uri,id:String,seen:MutableSet<String>,depth:Int=0):Long? {
        if(depth>=8||remaining<=0||!seen.add(id))return null
        var bytes=0L
        val entries=descendants(ctx,tree,id,remaining+1)?:return null
        for(entry in entries){
            if(--remaining<0)return null
            val amount=if(entry.directory)total(ctx,tree,entry.id,seen,depth+1)?:return null else entry.size?:return null
            if(Long.MAX_VALUE-bytes<amount)return null
            bytes+=amount
        }
        return bytes
    }
}
internal actual suspend fun listWorkspaceDirectory(path:List<String>):WorkspaceDirectory=withContext(Dispatchers.IO){
    try {
        val ctx=CremaAndroidContext.appContext()?:return@withContext WorkspaceDirectory(accessible=false)
        val tree=getConfiguredStorageFolderUri()?.let(Uri::parse)?:return@withContext WorkspaceDirectory(accessible=false)
        if(ctx.contentResolver.persistedUriPermissions.none{it.uri==tree&&it.isReadPermission})return@withContext WorkspaceDirectory(accessible=false)
        val treeRoot=DocumentsContract.getTreeDocumentId(tree)
        // Never trust an arbitrary persisted document ID: it must match the
        // tree itself or a currently enumerated direct CreamCloud child.
        val rootName=ctx.contentResolver.query(DocumentsContract.buildDocumentUriUsingTree(tree,treeRoot),arrayOf(DocumentsContract.Document.COLUMN_DISPLAY_NAME),null,null,null)?.use { c -> if(c.moveToFirst())c.getString(0) else null }
        val root=if(rootName.equals("CreamCloud",true)||treeRoot.substringAfterLast('/').substringAfterLast(':').equals("CreamCloud",true)) treeRoot else {
            descendants(ctx,tree,treeRoot)?.filter { it.directory&&it.name.equals("CreamCloud",true) }?.singleOrNull()?.id
                ?:return@withContext WorkspaceDirectory(accessible=false)
        }
        var parent=root
        for(childId in path){
            val child=descendants(ctx,tree,parent)?.singleOrNull{it.id==childId&&it.directory&&!(parent==root&&it.name.equals("Debug",true))}
                ?:return@withContext WorkspaceDirectory(accessible=false)
            parent=child.id
        }
        val children=descendants(ctx,tree,parent)?:return@withContext WorkspaceDirectory(accessible=false)
        val budget=DocumentBudget()
        val entries=children.filterNot{parent==root&&it.name.equals("Debug",true)}
            .sortedWith(compareBy<DocumentEntry>{!it.directory}.thenBy{it.name.lowercase()}).take(4000).map{entry->
                WorkspaceFileEntry(entry.id,entry.name,entry.directory,
                    if(entry.directory) budget.total(ctx,tree,entry.id,mutableSetOf()) else entry.size,
                    entry.time?.let{Instant.ofEpochMilli(it).toString()},entry.mime,
                    if(entry.directory)null else DocumentsContract.buildDocumentUriUsingTree(tree,entry.id).toString())
            }
        WorkspaceDirectory(entries,truncated=children.size>4000)
    } catch(e:Exception){WorkspaceDirectory(accessible=false)}
}
internal actual suspend fun loadWorkspaceImage(entry:WorkspaceFileEntry):ImageBitmap?=withContext(Dispatchers.IO){
    val location=entry.location?:return@withContext null
    val ctx=CremaAndroidContext.appContext()?:return@withContext null
    if(entry.media==WorkspaceMediaKind.IMAGE) runCatching{
        fun stream()=if(location.startsWith("content://")) ctx.contentResolver.openInputStream(Uri.parse(location))
            else File(location).takeIf{it.isFile}?.inputStream()
        val bounds=BitmapFactory.Options().apply{inJustDecodeBounds=true}
        stream()?.use{BitmapFactory.decodeStream(it,null,bounds)}
        val w=bounds.outWidth;val h=bounds.outHeight
        if(w<=0||h<=0||w>65536||h>65536||w.toLong()*h>80_000_000L)return@runCatching null
        var sample=1;while(w/sample>1600||h/sample>1600)sample*=2
        stream()?.use{BitmapFactory.decodeStream(it,null,BitmapFactory.Options().apply{inSampleSize=sample})}?.asImageBitmap()
    }.getOrNull() else if(entry.media==WorkspaceMediaKind.VIDEO&&android.os.Build.VERSION.SDK_INT>=27) runCatching{
        val retriever=MediaMetadataRetriever()
        try{
            if(location.startsWith("content://")) retriever.setDataSource(ctx,Uri.parse(location)) else retriever.setDataSource(location)
            retriever.getScaledFrameAtTime(1_000_000,MediaMetadataRetriever.OPTION_CLOSEST_SYNC,640,360)?.asImageBitmap()
        }finally{retriever.release()}
    }.getOrNull() else null
}
