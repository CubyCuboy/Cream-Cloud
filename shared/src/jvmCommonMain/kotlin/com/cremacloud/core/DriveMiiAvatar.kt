package com.cremacloud.core

import java.io.ByteArrayOutputStream
import java.io.DataOutputStream
import java.security.MessageDigest
import java.util.Base64
import java.util.zip.CRC32
import java.util.zip.DeflaterOutputStream

internal expect fun decodeMiiPngPixels(bytes: ByteArray, width: Int, height: Int): IntArray?

internal const val MII_SIDE = 32
internal const val MII_BYTES = MII_SIDE * MII_SIDE * 4
// Keep the compact 32 px cloud metadata protocol compatible with earlier Wii U.
internal const val MII_SOURCE_MAX_SIDE = 256
internal const val MII_SOURCE_MAX_BYTES = 320 * 1024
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
internal data class MiiRaster(val width:Int,val height:Int,val rgba:ByteArray) {
    init {
        require(width in 1..MII_SOURCE_MAX_SIDE && height in 1..MII_SOURCE_MAX_SIDE)
        require(rgba.size==width*height*4)
    }
}

/** Decode the actual portrait without first reducing it to the cloud-marker size. */
internal fun decodeMiiRaster(bytes:ByteArray):MiiRaster? {
    return runCatching {
    if(bytes.size !in 18..MII_SOURCE_MAX_BYTES)return null
    var width:Int
    var height:Int
    val pixels:IntArray
    if(bytes.size>=33 && bytes.copyOfRange(0,8).contentEquals(signature)) {
        if(bytes.be(8)!=13 || bytes.copyOfRange(12,16).decodeToString()!="IHDR")return null
        width=bytes.be(16);height=bytes.be(20)
        if(width !in 1..MII_SOURCE_MAX_SIDE || height !in 1..MII_SOURCE_MAX_SIDE)return null
        pixels = decodeMiiPngPixels(bytes, width, height) ?: return null
    } else {
        if(bytes.u(1)!=0 || bytes.u(2) !in listOf(2,10))return null
        width=bytes.le(12);height=bytes.le(14)
        if(width !in 1..MII_SOURCE_MAX_SIDE || height !in 1..MII_SOURCE_MAX_SIDE)return null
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
    val rgba=ByteArray(width*height*4)
    for(i in pixels.indices) {
        val p=pixels[i]
        rgba[i*4]=(p ushr 16).toByte();rgba[i*4+1]=(p ushr 8).toByte()
        rgba[i*4+2]=p.toByte();rgba[i*4+3]=(p ushr 24).toByte()
    }
    if((3 until rgba.size step 4).all { rgba[it]==0.toByte() }) return null
    MiiRaster(width,height,rgba)
}.getOrNull()
}

// Used only for the legacy cloud marker. All account UI uses the original raster.
internal fun decodeMiiRaw(bytes:ByteArray):ByteArray? = decodeMiiRaster(bytes)?.let(::miiThumbnail)

internal fun miiThumbnail(raster: MiiRaster): ByteArray {
    val raw=ByteArray(MII_BYTES)
    fun sample(x:Int,y:Int,channel:Int):Int=raster.rgba[(y*raster.width+x)*4+channel].toInt() and 255
    for(y in 0 until MII_SIDE) for(x in 0 until MII_SIDE) {
        val fx=x*(raster.width-1)*256/(MII_SIDE-1)
        val fy=y*(raster.height-1)*256/(MII_SIDE-1)
        val sx=fx shr 8;val sy=fy shr 8
        val nx=minOf(sx+1,raster.width-1);val ny=minOf(sy+1,raster.height-1)
        val tx=fx and 255;val ty=fy and 255
        for(channel in 0..3) {
            val top=sample(sx,sy,channel)*(256-tx)+sample(nx,sy,channel)*tx
            val bottom=sample(sx,ny,channel)*(256-tx)+sample(nx,ny,channel)*tx
            raw[(y*MII_SIDE+x)*4+channel]=((top*(256-ty)+bottom*ty) shr 16).toByte()
        }
    }
    return raw
}

internal actual fun driveMiiPng(avatar:DriveMiiAvatar):ByteArray? {
    val verified=validatedDriveMii(avatar.profileId,avatar.rgbaBase64,avatar.sha256) ?: return null
    return miiRasterPng(MiiRaster(MII_SIDE,MII_SIDE,Base64.getDecoder().decode(verified.rgbaBase64)))
}

internal fun miiRasterPng(raster:MiiRaster):ByteArray {
    val raw=raster.rgba
    fun DataOutputStream.chunk(name:String,bytes:ByteArray){
        val type=name.encodeToByteArray()
        writeInt(bytes.size);write(type);write(bytes)
        writeInt(CRC32().apply { update(type);update(bytes) }.value.toInt())
    }
    val compressed=ByteArrayOutputStream()
    DeflaterOutputStream(compressed).use { z ->
        for(y in 0 until raster.height) {
            z.write(0);z.write(raw,y*raster.width*4,raster.width*4)
        }
    }
    val header=ByteArrayOutputStream().apply {
        DataOutputStream(this).use { out -> out.writeInt(raster.width);out.writeInt(raster.height);out.write(byteArrayOf(8,6,0,0,0)) }
    }.toByteArray()
    return ByteArrayOutputStream().apply {
        DataOutputStream(this).use { out ->
            out.write(signature);out.chunk("IHDR",header);out.chunk("IDAT",compressed.toByteArray());out.chunk("IEND",byteArrayOf())
        }
    }.toByteArray()
}

/** Re-encode verified image pixels for the ACT portrait file, never copy arbitrary ZIP data. */
internal fun miiRasterTga(raster:MiiRaster):ByteArray {
    val bytes=ByteArray(18+raster.rgba.size)
    bytes[2]=2
    bytes[12]=raster.width.toByte();bytes[13]=(raster.width ushr 8).toByte()
    bytes[14]=raster.height.toByte();bytes[15]=(raster.height ushr 8).toByte()
    bytes[16]=32;bytes[17]=0x28
    for(i in 0 until raster.width*raster.height) {
        val src=i*4;val dst=18+src
        bytes[dst]=raster.rgba[src+2];bytes[dst+1]=raster.rgba[src+1]
        bytes[dst+2]=raster.rgba[src];bytes[dst+3]=raster.rgba[src+3]
    }
    return bytes
}
