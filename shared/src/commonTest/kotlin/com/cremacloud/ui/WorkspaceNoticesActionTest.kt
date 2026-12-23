package com.cremacloud.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotEquals
import kotlin.test.assertNull
import kotlin.test.assertFalse

class WorkspaceNoticesActionTest {
    @Test fun legacyMessageAndActionRoundTrip() {
        val legacy=decodeWorkspaceNotices("0[tone:SUCCESS] Archivo recibido")
        assertEquals(1,legacy.size)
        assertNull(legacy.single().action)
        val first=WorkspaceNotice("recibido: Café|vídeo.mp4",false,tone=NoticeTone.SUCCESS,
            action=WorkspaceNoticeAction(WorkspaceNoticeActionKind.RECEIVED,"ab-1"))
        val second=first.copy(action=WorkspaceNoticeAction(WorkspaceNoticeActionKind.RECEIVED,"ab-2"))
        assertNotEquals(first.key,second.key)
        val persisted=encodeWorkspaceNotices(listOf(first,second)+legacy)
        assertEquals(listOf(first,second)+legacy,decodeWorkspaceNotices(persisted))
    }

    @Test fun incomingActionRequiresExactPeerAndSurvivesRoundTrip() {
        val first=WorkspaceNotice("pendiente",false,tone=NoticeTone.INFO,
            action=WorkspaceNoticeAction(WorkspaceNoticeActionKind.INCOMING,"abc","http://192.168.1.2:8080"))
        val second=first.copy(action=first.action!!.copy(peer="http://192.168.1.3:8080"))
        assertNotEquals(first.key,second.key)
        assertEquals(listOf(first,second),decodeWorkspaceNotices(encodeWorkspaceNotices(listOf(first,second))))
        assertNull(decodeWorkspaceNotices("v2|0|INFO||INCOMING|abc|Pendiente sin origen").single().action)
    }

    @Test fun completedOfferNeverClearsAnotherPeersIdenticalIdOrLocalHistory() {
        fun offer(id:String,peer:String)=WorkspaceNotice("f",false,tone=NoticeTone.ERROR,action=WorkspaceNoticeAction(WorkspaceNoticeActionKind.INCOMING,id,peer))
        val a=offer("1","desk");val other=offer("1","console");val ongoing=offer("2","desk")
        val local=WorkspaceNotice("locally generated",true)
        assertEquals(listOf(other,ongoing,local),keepCurrentOffers(listOf(a,other,ongoing,local),"desk",setOf("2")))
    }

    @Test fun corruptOrUntrustedIdentifierIsNeverActionable() {
        val bad=WorkspaceNotice("Aviso",false,action=WorkspaceNoticeAction(WorkspaceNoticeActionKind.INCOMING,"../../sd/foo"))
        assertFalse(bad.action!!.valid)
        assertNull(decodeWorkspaceNotices(encodeWorkspaceNotices(listOf(bad))).single().action)
        val forged=decodeWorkspaceNotices("v2|0|ERROR||INCOMING|/sd/foo|Abrir")
        assertNull(forged.single().action)
        val text=decodeWorkspaceNotices("0[tone:INFO] [action:RECEIVED:abc] texto")
        assertNull(text.single().action)
    }
}
