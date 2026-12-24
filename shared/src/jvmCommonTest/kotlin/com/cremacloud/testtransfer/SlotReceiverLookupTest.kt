package com.cremacloud.testtransfer

import kotlin.test.*
import java.io.File
import java.nio.file.Files
import java.util.Properties
import java.util.zip.ZipOutputStream
import java.util.zip.ZipEntry

class SlotReceiverLookupTest {
    @Test fun matchesExactPeerAndScopeOnly() {
        val root=Files.createTempDirectory("cc-slots-synthetic").toFile()
        try {
            val receipt="a".repeat(64);val account="b".repeat(64)
            val gameDir=File(root,receipt).apply{mkdirs()}
            File(gameDir,"files").mkdirs();File(gameDir,"files/demo").writeText("synthetic")
            Properties().apply{
                setProperty("games","1");setProperty("0.id","0005000012345678")
                setProperty("0.profiles","2");setProperty("0.0.id","80000002");setProperty("0.1.id","common")
            }.let{p->File(gameDir,"receipt.properties").outputStream().use{p.store(it,null)}}
            val ac=File(root,account).apply{mkdirs()}
            File(ac,"receipt.properties").writeText("games=0\n")
            ZipOutputStream(File(ac,"backup.zip").outputStream()).use{z->
                listOf("creamcloud-account.json","mlc01/usr/save/system/act/80000002/account.dat").forEach{
                    z.putNextEntry(ZipEntry(it));z.write("synthetic".toByteArray());z.closeEntry()
                }
            }
            fun rec(id:String,cat:String,ip:String="192.168.1.9")=TransferredFileRecord(
                id,"backup.zip","application/zip",128,id,true,TransferDirection.RECEIVED_FROM_CLIENT,
                "Wii U ($ip)",null,null,"2026-12-24",peerDeviceType="wiiu_app",peerDeviceName="Wii U",transport=PeerTransport.LAN,storageCategory=cat
            )
            val records=listOf(rec(receipt,SAVES_FOLDER),rec(account,ACCOUNTS_FOLDER),rec(receipt,SAVES_FOLDER,"192.168.1.10"))
            val game=SlotReceiverLookup.key('G',"0005000012345678",false,listOf("common","80000002"))!!
            assertEquals("21d1f9814cb8e186bd3c44b824ad0c2aa2a476a0d28d9627dacbe4a4333fb247",game)
            assertEquals(1,SlotReceiverLookup.query(root,records,"Wii U","192.168.1.9","wiiu_app",game).matches)
            assertEquals(0,SlotReceiverLookup.query(root,records,"Other","192.168.1.9","wiiu_app",game).matches)
            val off=SlotReceiverLookup.key('A',"",false,listOf("80000002"))!!
            val on=SlotReceiverLookup.key('A',"",true,listOf("80000002"))!!
            assertNotEquals(off,on)
            assertEquals(1,SlotReceiverLookup.query(root,records,"Wii U","192.168.1.9","wiiu_app",off).matches)
            assertEquals(0,SlotReceiverLookup.query(root,records,"Wii U","192.168.1.9","wiiu_app",on).matches)
        }finally{root.deleteRecursively()}
    }
}
