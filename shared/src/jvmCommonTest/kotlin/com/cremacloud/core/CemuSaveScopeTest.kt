package com.cremacloud.core

import com.cremacloud.ui.favoriteProfileEntry
import com.cremacloud.ui.matchingFavorite
import java.io.File
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream
import kotlin.test.*

class CemuSaveScopeTest {
    private val gameId="0005000010190000"
    private val primary="80000001"
    private val other="80000028"
    private val orphan="80000099"

    private fun fixture(root:File): CemuInstall {
        fun write(path:String,data:String) { root.resolve(path).apply { parentFile.mkdirs();writeText(data) } }
        for(id in listOf(primary,other)) write("usr/save/system/act/$id/account.dat","Synthetic Mii")
        for(id in listOf(primary,other,orphan,"common")) write("usr/save/00050000/10190000/user/$id/save.dat",id)
        return CemuSaves.inventory(LocalCemuEntry(root),null)
    }

    @Test fun favoritesUseRootEmulatorAndProfileName() {
        val root=Files.createTempDirectory("cream-profile-identity").toFile()
        try {
            val cemu=fixture(root.resolve("cemu"))
            val cloned=fixture(root.resolve("clone"))
            val fractal=cemu.copy(emulator=WiiUEmulator.FRACTAL)
            assertNotEquals(cemu.favoriteScopeId(),cloned.favoriteScopeId())
            assertNotEquals(cemu.favoriteScopeId(),fractal.favoriteScopeId())
            val identities=cemu.profiles.map { it.id to it.name }
            val favorite=assertNotNull(favoriteProfileEntry(cemu.favoriteScopeId(),primary,identities.single { it.first==primary }.second))
            assertEquals(primary,matchingFavorite(setOf(favorite),cemu.favoriteScopeId(),identities))
            assertNull(matchingFavorite(setOf(favorite),cloned.favoriteScopeId(),identities))
            assertNull(matchingFavorite(setOf(favorite),fractal.favoriteScopeId(),identities))
            assertNull(matchingFavorite(setOf(favorite),cemu.favoriteScopeId(),listOf(primary to "Otro Mii")))
        } finally { root.deleteRecursively() }
    }

    @Test fun onlyExplicitRegisteredScopeAndSharedChoiceAreExported() {
        val root=Files.createTempDirectory("cream-profile-scope").toFile()
        try {
            val install=fixture(root)
            val game=install.titles.single { it.id==gameId }
            val local=LocalCemuEntry(root)
            val eligible=install.profilesWithSaves(game)
            assertEquals(setOf(primary,other),eligible.map { it.id }.toSet())
            assertTrue(localSaveScope(null,eligible).isEmpty())
            assertTrue(localSaveScope(orphan,eligible).isEmpty())
            assertTrue(localSaveScope("common",eligible).isEmpty())
            assertEquals(setOf(primary,other),localSaveScope(ALL_LOCAL_PROFILES,eligible))
            assertEquals(setOf(primary),localSaveScope(primary,eligible))
            assertEquals(setOf("common"),localSaveScope("common",eligible,true))
            fun entries(ids:Set<String>,shared:Boolean)=collectSaveScope(local,install,install,game,ids,shared)
            val one=entries(setOf(primary),false)
            assertEquals(setOf(primary),one.map { it.profile }.toSet())
            assertEquals(primary,one.single { !it.directory }.open!!.invoke().use { it.readBytes().decodeToString() })
            val multi=entries(setOf(primary,other),true)
            assertEquals(setOf(primary,other,"common"),multi.map { it.profile }.toSet())
            assertEquals(1,multi.count { it.profile=="common"&&!it.directory })
            assertFalse(multi.any { it.path.contains("/act/")||it.path.contains(orphan) })
            assertEquals(setOf(primary,other),entries(setOf(primary,other),false).map { it.profile }.toSet())
            assertEquals(setOf("common"),entries(setOf("common"),false).map { it.profile }.toSet())
            assertFailsWith<IllegalStateException>{entries(setOf(orphan),false)}
        } finally { root.deleteRecursively() }
    }

    @Test fun changedIdentityAndSaveCoverageFailClosed() {
        val root=Files.createTempDirectory("cream-profile-stale").toFile()
        try {
            val install=fixture(root)
            val game=install.titles.single { it.id==gameId }
            val local=LocalCemuEntry(root)
            fun collect(current:CemuInstall,title:CemuTitle?=game)=collectSaveScope(local,install,current,title,setOf(primary),false)
            assertFailsWith<IllegalStateException>{collect(install.copy(rootId="other-root"))}
            assertFailsWith<IllegalStateException>{collect(install.copy(profiles=install.profiles.map { if(it.id==primary)it.copy(name="Nuevo perfil")else it }))}
            assertFailsWith<IllegalStateException>{collect(install.copy(titles=install.titles.map { it.copy(saves=it.saves-primary) }))}
            assertFailsWith<IllegalStateException>{collect(install.copy(titles=install.titles+CemuTitle("0005000010190001","New",listOf(primary))),null)}
        } finally { root.deleteRecursively() }
    }

    @Test fun archivePortraitsNeverBorrowAnotherProfilesImage() {
        val archive=Files.createTempFile("cream-portrait-scope", ".zip").toFile()
        try {
            fun png(channel:Int):ByteArray=miiRasterPng(MiiRaster(48,48,ByteArray(48*48*4){ i -> if(i%4==3||i%4==channel)255.toByte() else 0 }))
            val red=png(0);val blue=png(2)
            ZipOutputStream(archive.outputStream()).use { out ->
                fun write(path:String,bytes:ByteArray) { out.putNextEntry(ZipEntry(path));out.write(bytes);out.closeEntry() }
                for((id,portrait) in listOf(primary to red,other to blue)) {
                    write("mlc01/usr/save/system/act/$id/account.dat", "fixture".encodeToByteArray())
                    write("mlc01/usr/save/system/act/$id/miiimg00.png",portrait)
                }
                write("mlc01/usr/save/system/act/$orphan/miiimg00.png",red)
            }
            val images=ZipFile(archive).use { AccountBackups.profilePortraitsFromZip(it,listOf(primary,other,orphan)) }
            assertEquals(setOf(primary,other),images.keys)
            assertContentEquals(assertNotNull(decodeMiiRaster(red)).rgba,assertNotNull(decodeMiiRaster(images.getValue(primary))).rgba)
            assertContentEquals(assertNotNull(decodeMiiRaster(blue)).rgba,assertNotNull(decodeMiiRaster(images.getValue(other))).rgba)
            val a=AccountProfileInfo(primary,"Name",red)
            assertEquals(a,AccountProfileInfo(primary,"Name",red.copyOf()))
            assertNotEquals(a,AccountProfileInfo(primary,"Name",blue))
        } finally { archive.delete() }
    }
}
