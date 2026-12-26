package com.cremacloud.core

import java.nio.file.Files
import kotlin.test.*

class LocalProfileAppearanceTest {
    @Test fun importsOnlyIntoExplicitProfileAndRecoversLastVerifiedAppearance(){
        val tmp=Files.createTempDirectory("cc-public-appearance-").toFile()
        try{
            val root=LocalCemuEntry(tmp)
            val parent=tmp.resolve("usr/save/system/act")
            val native=parent.resolve("8000000a/account.dat").also{it.parentFile.mkdirs();it.writeText("synthetic untouched")}
            val other=parent.resolve("80000001/account.dat").also{it.parentFile.mkdirs();it.writeText("unrelated")}
            val first=LocalProfileAppearance.Public("Café", null)
            assertFails{ LocalProfileAppearance.save(root,"../escape",first) }
            assertFails{ LocalProfileAppearance.save(root,"80000009",first) }
            LocalProfileAppearance.save(root,"8000000a",first)
            val avatar=driveMiiPng(requireNotNull(driveMiiFromRaw("80000001",ByteArray(MII_BYTES){(it%255).toByte()})))
            assertNotNull(avatar)
            LocalProfileAppearance.save(root,"8000000a",LocalProfileAppearance.Public("Segundo",avatar))
            assertEquals("Segundo",LocalProfileAppearance.read(root,"8000000a")?.label)
            assertContentEquals(avatar,LocalProfileAppearance.read(root,"8000000a")?.png)
            assertNull(LocalProfileAppearance.read(root,"80000001"))
            val latest=tmp.resolve("CreamCloud-Profiles").listFiles()!!.maxBy{it.name}
            latest.writeBytes(byteArrayOf(1,2,3))
            assertEquals("Café",LocalProfileAppearance.read(root,"8000000a")?.label)
            assertEquals("synthetic untouched",native.readText())
            assertEquals("unrelated",other.readText())
        }finally{tmp.deleteRecursively()}
    }
}
