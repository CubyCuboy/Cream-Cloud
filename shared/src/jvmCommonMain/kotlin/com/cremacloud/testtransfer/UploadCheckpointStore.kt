package com.cremacloud.testtransfer

import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption.ATOMIC_MOVE
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
import java.util.UUID

/** Sender checkpoints contain no payload, path, IP or credentials. The key
 * binds the peer + filename + complete verified content. Never roll an
 * unknown final acknowledgement into a new upload ID automatically. */
internal class UploadCheckpointStore(private val dir:File) {
 data class Mark(val id:String,val consent:String,val offset:Int,val started:String)
 private fun file(key:String):File { require(key.matches(Regex("[0-9a-f]{64}")));return File(dir,key+".mark") }
 @Synchronized fun open(key:String,bytes:Int,started:String):Mark {
    val f=file(key)
    if(f.exists()) {
        val lines=f.readLines()
        val offset=lines.getOrNull(2)?.toIntOrNull()
        if(lines.size!=4||!lines[0].matches(Regex("[0-9a-f]{32}"))||!lines[1].matches(Regex("[0-9a-f]{32}"))||
           offset==null || offset !in 0 until bytes || offset%ResumeUploadStore.BLOCK!=0 ||
           runCatching{java.time.Instant.parse(lines[3])}.isFailure) throw IOException("Invalid transfer checkpoint")
        return Mark(lines[0],lines[1],offset,lines[3])
    }
    val mark=Mark(UUID.randomUUID().toString().replace("-",""),UUID.randomUUID().toString().replace("-",""),0,started)
    write(key,mark);return mark
 }
 @Synchronized fun write(key:String,m:Mark){
    if(!dir.isDirectory&&!dir.mkdirs())throw IOException("Transfer checkpoint folder unavailable")
    val f=file(key);val tmp=Files.createTempFile(dir.toPath(),"mark-",".tmp")
    try{tmp.toFile().writeText(listOf(m.id,m.consent,m.offset.toString(),m.started).joinToString("\n"))
        Files.move(tmp,f.toPath(),REPLACE_EXISTING,ATOMIC_MOVE)
    } finally{Files.deleteIfExists(tmp)}
 }
 @Synchronized fun finish(key:String){Files.deleteIfExists(file(key).toPath())}
}
