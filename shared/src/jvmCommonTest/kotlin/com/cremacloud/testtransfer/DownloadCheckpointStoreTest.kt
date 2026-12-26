package com.cremacloud.testtransfer

import kotlin.test.*

internal class DownloadCheckpointStoreTest {
    private val block=ResumeUploadStore.BLOCK
    private val offer=OutboxFileSummary("sample","sample.bin","application/octet-stream",
        block*3,"a".repeat(64),"2026-01-01T00:00:00Z")
    private val peer="http://127.0.0.1:1000"
    @Test fun onlyExactLiveOfferUsesRetainedVerifiedPrefix() {
        val store=DownloadCheckpointStore()
        val bytes=ByteArray(offer.sizeBytes)
        store.remember(peer,offer,bytes,block)
        assertEquals(block,store.progress(peer,offer))
        assertEquals(0,store.progress("http://127.0.0.1:1001",offer))
        for(changed in listOf(offer.copy(id="another"),offer.copy(sha256="b".repeat(64)),
            offer.copy(filename="other.bin"),offer.copy(sizeBytes=offer.sizeBytes+1),
            offer.copy(mimeType="image/png")))assertEquals(0,store.progress(peer,changed))
        store.reconcile(peer,listOf(offer))
        val retained=assertNotNull(store.take(peer,offer.copy(confirmedBytes=block)))
        assertSame(bytes,retained.bytes)
        assertEquals(block,retained.offset)
        assertEquals(0,store.progress(peer,offer))
        assertNull(store.take(peer,offer))
    }
    @Test fun boundaryAndExpiryNeverAdvertiseFalseProgress() {
        var now=100L
        val store=DownloadCheckpointStore{now}
        val bytes=ByteArray(offer.sizeBytes)
        for(invalid in listOf(-1,0,block-1,offer.sizeBytes)) {
            store.remember(peer,offer,bytes,invalid)
            assertEquals(0,store.progress(peer,offer))
        }
        store.remember(peer,offer,bytes,block)
        store.reconcile(peer,emptyList())
        assertEquals(0,store.progress(peer,offer))
        store.remember(peer,offer,bytes,block)
        now+=31L*60*1_000_000_000
        assertEquals(0,store.progress(peer,offer))
    }
}
