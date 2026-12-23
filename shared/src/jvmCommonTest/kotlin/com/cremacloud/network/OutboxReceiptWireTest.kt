package com.cremacloud.network

import com.cremacloud.testtransfer.HttpTestTransferClient
import com.cremacloud.testtransfer.OutboxFileSummary
import com.sun.net.httpserver.HttpServer
import java.net.InetSocketAddress
import java.util.concurrent.atomic.AtomicInteger
import kotlinx.coroutines.runBlocking
import kotlin.test.*

class OutboxReceiptWireTest {
    @Test fun sendOnlyNegotiatedScopedFailureAfterLocalError() = runBlocking {
        val peer=HttpServer.create(InetSocketAddress("127.0.0.1",0),0)
        val count=AtomicInteger()
        val digest="a".repeat(64)
        peer.createContext("/api/v1/test-files/outbox-error/wiiu-a"){x->
            val valid=x.requestMethod=="POST" && x.requestHeaders.getFirst("X-Crema-Sha256")==digest &&
                x.requestBody.use{it.read()} == -1
            count.incrementAndGet();x.sendResponseHeaders(if(valid)200 else 400,-1);x.close()
        }
        peer.start()
        try{
            val url="http://127.0.0.1:${peer.address.port}"
            val c=HttpTestTransferClient(1000,1000)
            val item=OutboxFileSummary("wiiu-a","test.bin","application/octet-stream",16,digest,"",1)
            assertFalse(c.reportOutboxFailure(url,item.copy(receiptVersion=0)))
            assertFalse(c.reportOutboxFailure(url,item.copy(id="../other")))
            assertEquals(0,count.get())
            assertTrue(c.reportOutboxFailure(url,item));assertEquals(1,count.get())
            assertFalse(c.reportOutboxFailure(url,item.copy(id="unrelated")))
        }finally{peer.stop(0)}
    }
}
