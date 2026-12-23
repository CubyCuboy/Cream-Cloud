package com.cremacloud.core

import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.graphics.toArgb
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
import java.io.ByteArrayOutputStream
import java.io.DataOutputStream
import java.security.MessageDigest
import java.util.Base64
import java.util.zip.CRC32
import java.util.zip.DeflaterOutputStream

internal const val MII_SIDE = 32
internal const val MII_BYTES = MII_SIDE * MII_SIDE * 4
private const val ENCODED_LENGTH = ((MII_BYTES + 2) / 3) * 4
private val profileIdPattern = Regex("8[0-9a-fA-F]{7}")
private val digestPattern = Regex("[0-9a-f]{64}")
private val signature = byteArrayOf(-119,80,78,71,13,10,26,10)
private fun hash(bytes:ByteArray) = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

internal fun validatedDriveMii(profile: String?, encoded: String?, sha:String?): DriveMiiAvatar? {
    if(profile == null || encoded == null || sha == null || !profileIdPattern.matches(profile) ||
        encoded.length != ENCODED_LENGTH || !digestPattern.matches(sha)) return null
    val raw = runCatching { Base64.getDecoder().decode(encoded) }.getOrNull() ?: return null
    if(raw.size != MII_BYTES || Base64.getEncoder().encodeToString(raw) != encoded || hash(raw) != sha ||
        (3 until raw.size step 4).none { raw[it] != 0.toByte() }) return null
    return DriveMiiAvatar(profile.lowercase(),encoded,sha)
}

internal fun driveMiiFromRaw(profile:String, rgba:ByteArray):DriveMiiAvatar? =
    if(rgba.size != MII_BYTES) null else validatedDriveMii(profile,Base64.getEncoder().encodeToString(rgba),hash(rgba))

private fun ByteArray.u(i:Int)=this[i].toInt() and 255
private fun ByteArray.le(i:Int)=u(i) or (u(i+1) shl 8)
private fun ByteArray.be(i:Int)=(u(i) shl 24) or (u(i+1) shl 16) or (u(i+2) shl 8) or u(i+3)

/* Only decode a bounded true image from miiimg00.*. The Wii U format is a
 * 24/32-bit TGA (including RLE); PNG is accepted only with bounded IHDR. */
internal fun decodeMiiRaw(bytes:ByteArray):ByteArray? {
    return runCatching {
    if(bytes.size !in 18..262144)return null
    var width:Int
    var height:Int
    val pixels:IntArray
    if(bytes.size>=33 && bytes.copyOfRange(0,8).contentEquals(signature)) {
        if(bytes.be(8)!=13 || bytes.copyOfRange(12,16).decodeToString()!="IHDR")return null
        width=bytes.be(16);height=bytes.be(20)
        if(width !in 1..256 || height !in 1..256)return null
        val bitmap=decodeImagePreviewOrNull(bytes,"miiimg00.png","image/png") ?: return null
        if(bitmap.width!=width || bitmap.height!=height)return null
        val map=bitmap.toPixelMap()
        pixels=IntArray(width*height){ i -> map[i%width,i/width].toArgb() }
    } else {
        if(bytes.u(1)!=0 || bytes.u(2) !in listOf(2,10))return null
        width=bytes.le(12);height=bytes.le(14)
        if(width !in 1..256 || height !in 1..256)return null
        val stride=bytes.u(16)/8
        if(bytes.u(16) !in listOf(24,32) || stride !in 3..4)return null
        var offset=18+bytes.u(0)
        var pos=0
        val descriptor=bytes.u(17)
        pixels=IntArray(width*height)
        while(pos<pixels.size){
            val code=if(bytes.u(2)==10)bytes.u(offset++) else 0
            val repeated=bytes.u(2)==10 && code and 128 !=0
            val count=if(bytes.u(2)==10)(code and 127)+1 else pixels.size-pos
            if(count>pixels.size-pos || offset+(if(repeated)1 else count)*stride>bytes.size)return null
            repeat(count){ k ->
                val src=offset+(if(repeated)0 else k)*stride
                var x=pos%width;var y=pos/width
                if(descriptor and 0x20==0)y=height-1-y
                if(descriptor and 0x10!=0)x=width-1-x
                val a=if(stride==4 && descriptor and 15 !=0)bytes.u(src+3) else 255
                pixels[y*width+x]=(a shl 24) or (bytes.u(src+2) shl 16) or (bytes.u(src+1) shl 8) or bytes.u(src)
                pos++
            }
            offset+=(if(repeated)1 else count)*stride
        }
    }
    val raw=ByteArray(MII_BYTES)
    for(y in 0 until MII_SIDE) for(x in 0 until MII_SIDE){
        // Preserve straight RGBA byte order independently of host endian.
        val fx=x*(width-1)*256/(MII_SIDE-1);val fy=y*(height-1)*256/(MII_SIDE-1)
        val sx=fx shr 8;val sy=fy shr 8;val nx=minOf(sx+1,width-1);val ny=minOf(sy+1,height-1)
        val tx=fx and 255;val ty=fy and 255
        val a=pixels[sy*width+sx];val b=pixels[sy*width+nx];val c=pixels[ny*width+sx];val d=pixels[ny*width+nx]
        for((channel,shift) in intArrayOf(16,8,0,24).withIndex()){
            val top=(((a ushr shift) and 255)*(256-tx)+((b ushr shift) and 255)*tx) shr 8
            val bottom=(((c ushr shift) and 255)*(256-tx)+((d ushr shift) and 255)*tx) shr 8
            raw[(y*MII_SIDE+x)*4+channel]=((top*(256-ty)+bottom*ty) shr 8).toByte()
        }
    }
    raw
}.getOrNull()
}

/* Reconstitute a small PNG from validated RGBA using only portable JVM APIs. */
internal actual fun driveMiiPng(avatar:DriveMiiAvatar):ByteArray? {
    val verified=validatedDriveMii(avatar.profileId,avatar.rgbaBase64,avatar.sha256) ?: return null
    val raw=Base64.getDecoder().decode(verified.rgbaBase64)
    fun DataOutputStream.chunk(name:String,bytes:ByteArray){
        val type=name.encodeToByteArray()
        writeInt(bytes.size);write(type);write(bytes)
        writeInt(CRC32().apply { update(type);update(bytes) }.value.toInt())
    }
    val compressed=ByteArrayOutputStream()
    DeflaterOutputStream(compressed).use { z ->
        for(y in 0 until MII_SIDE) {
            z.write(0);z.write(raw,y*MII_SIDE*4,MII_SIDE*4)
        }
    }
    val header=ByteArrayOutputStream().apply {
        DataOutputStream(this).use { out -> out.writeInt(MII_SIDE);out.writeInt(MII_SIDE);out.write(byteArrayOf(8,6,0,0,0)) }
    }.toByteArray()
    return ByteArrayOutputStream().apply {
        DataOutputStream(this).use { out ->
            out.write(signature);out.chunk("IHDR",header);out.chunk("IDAT",compressed.toByteArray());out.chunk("IEND",byteArrayOf())
        }
    }.toByteArray()
}
