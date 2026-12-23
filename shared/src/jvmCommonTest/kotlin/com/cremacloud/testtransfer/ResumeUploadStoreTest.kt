package com.cremacloud.testtransfer

import com.cremacloud.core.JsonCodec
import com.cremacloud.network.HttpRequest
import com.cremacloud.network.HttpParseException
import com.cremacloud.network.NetworkHelpers
import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertContentEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertTrue

class ResumeUploadStoreTest {
    @Test
    fun interruptedBlocksAreIdempotentAndCannotCrossPeers() {
        val spool = Files.createTempDirectory("cream-resume-test").toFile()
        var committed = 0
        val all = ByteArray(ResumeUploadStore.BLOCK * 2 + 79) { (it * 19).toByte() }
        val sha = NetworkHelpers.sha256Hex(all)
        val id = "0123456789abcdef0123456789abcdef"
        fun request(offset: Int): HttpRequest {
            val block = all.copyOfRange(offset, minOf(offset + ResumeUploadStore.BLOCK, all.size))
            return HttpRequest("POST", ResumeUploadStore.PATH, mapOf(
                "x-crema-resume-id" to id, "x-crema-offset" to offset.toString(),
                "x-crema-total" to all.size.toString(), "x-crema-sha256" to sha,
                "x-crema-block-sha256" to NetworkHelpers.sha256Hex(block), "x-crema-filename" to "clip.mp4",
                "x-crema-mime" to "video/mp4", "x-crema-sender" to "Wii%20U", "x-crema-device-type" to "wiiu_app"
            ), block)
        }
        val store = ResumeUploadStore()
        fun send(offset: Int, peer: String = "192.168.1.3", req: HttpRequest = request(offset)) =
            store.accept(req,peer,spool) {
                committed++
                assertContentEquals(all,it.body)
                """{"status":"stored","verified_sha256":true}"""
            }
        try {
            val first = send(0)
            assertEquals(ResumeUploadStore.BLOCK, JsonCodec.parseObject(first).intOrNull("offset"))
            assertEquals(first,send(0)) // ACK lost, same block replayed after transport interruption.
            assertEquals(1,spool.listFiles()!!.size)
            assertEquals(403,assertFailsWith<HttpParseException> { send(ResumeUploadStore.BLOCK,"192.168.1.4") }.statusCode)
            assertEquals(409,assertFailsWith<HttpParseException> { send(ResumeUploadStore.BLOCK * 2) }.statusCode)
            val next = request(ResumeUploadStore.BLOCK)
            assertEquals(422,assertFailsWith<HttpParseException> { send(ResumeUploadStore.BLOCK,req=next.copy(body=ByteArray(next.body.size))) }.statusCode)
            assertEquals(ResumeUploadStore.BLOCK * 2, JsonCodec.parseObject(send(ResumeUploadStore.BLOCK)).intOrNull("offset"))
            val last = send(ResumeUploadStore.BLOCK * 2)
            assertTrue(JsonCodec.parseObject(last).boolOrNull("verified_sha256") == true)
            assertEquals(last,send(ResumeUploadStore.BLOCK * 2)) // final ACK lost; no second import.
            assertEquals(1,committed)
            assertTrue(spool.listFiles()!!.isEmpty())
        } finally { store.clear(); spool.deleteRecursively() }
    }

    @Test
    fun expiryAndExplicitCloseDoNotPromotePartialFiles() {
        val spool = Files.createTempDirectory("cream-resume-expire").toFile()
        var time = 0L
        val store = ResumeUploadStore { time }
        val bytes = ByteArray(ResumeUploadStore.BLOCK + 1) { 3 }
        fun request(offset: Int) : HttpRequest {
            val block = bytes.copyOfRange(offset, minOf(offset + ResumeUploadStore.BLOCK, bytes.size))
            return HttpRequest("POST",ResumeUploadStore.PATH,mapOf(
                "x-crema-resume-id" to "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "x-crema-offset" to offset.toString(),
                "x-crema-total" to bytes.size.toString(), "x-crema-sha256" to NetworkHelpers.sha256Hex(bytes),
                "x-crema-block-sha256" to NetworkHelpers.sha256Hex(block), "x-crema-filename" to "a.zip",
                "x-crema-mime" to "application/zip", "x-crema-sender" to "PC", "x-crema-device-type" to "windows_cemu"
            ),block)
        }
        try {
            store.accept(request(0),"peer",spool) { error("Partial must not commit") }
            store.clear("peer")
            assertTrue(spool.listFiles()!!.isEmpty())
            store.accept(request(0),"peer",spool) { error("Partial must not commit") }
            time=16L*60*1_000_000_000L
            assertEquals(409,assertFailsWith<HttpParseException> { store.accept(request(ResumeUploadStore.BLOCK),"peer",spool){error("Expired")} }.statusCode)
            assertTrue(spool.listFiles()!!.isEmpty())
        }finally { store.clear();spool.deleteRecursively() }
    }
    @Test
    fun realPauseKeepsVerifiedBoundaryAndCancellationRejectsLateRetry() {
        val spool=Files.createTempDirectory("cream-paused").toFile()
        val store=ResumeUploadStore()
        val data=ByteArray(ResumeUploadStore.BLOCK+7){8}
        val id="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
        fun req(offset:Int):HttpRequest {
            val block=data.copyOfRange(offset,minOf(offset+ResumeUploadStore.BLOCK,data.size))
            return HttpRequest("POST",ResumeUploadStore.PATH,mapOf(
                "x-crema-resume-id" to id,"x-crema-offset" to offset.toString(),"x-crema-total" to data.size.toString(),
                "x-crema-sha256" to NetworkHelpers.sha256Hex(data),"x-crema-block-sha256" to NetworkHelpers.sha256Hex(block),
                "x-crema-filename" to "a.zip","x-crema-mime" to "application/zip","x-crema-sender" to "Wii%20U",
                "x-crema-device-type" to "wiiu_app","x-crema-pause-version" to "1"),block)
        }
        fun send(offset:Int)=store.accept(req(offset),"peer",spool){error("Cancelled upload must never commit")}
        try {
            send(0)
            val row=store.controlledReceives.value.single()
            assertTrue(store.control(row.id,TransferControlAction.PAUSE))
            assertEquals("paused",JsonCodec.parseObject(send(ResumeUploadStore.BLOCK)).stringOrNull("status"))
            assertEquals(ResumeUploadStore.BLOCK.toLong(),store.controlledReceives.value.single().sample?.bytes)
            assertTrue(store.control(row.id,TransferControlAction.RESUME))
            assertTrue(store.control(row.id,TransferControlAction.CANCEL))
            assertTrue(store.controlledReceives.value.isEmpty())
            assertTrue(spool.listFiles()!!.isEmpty())
            assertEquals(403,assertFailsWith<HttpParseException>{send(ResumeUploadStore.BLOCK)}.statusCode)
        } finally {store.clear();spool.deleteRecursively()}
    }

}
