package com.cremacloud.core
import kotlin.test.*
class WorkspaceFilesTest {
    @Test fun stableCarouselAndMediaKinds() {
        val image=WorkspaceFileEntry("1","sample.png",false,1024,null,"image/png","/local/sample.png")
        val folder=WorkspaceFileEntry("folder","Not a video.mp4",true,null,null,"inode/directory")
        val video=WorkspaceFileEntry("2","sample.mp4",false,3000000000L,null,"video/mp4","/local/sample.mp4")
        val audio=WorkspaceFileEntry("3","sample.ogg",false,123,null,"audio/ogg","content://workspace/3")
        val unknown=WorkspaceFileEntry("4","sample.pdf",false,512,null,"application/pdf","/local/sample.pdf")
        val list=listOf(folder,image,video,audio,unknown,image)
        assertEquals(WorkspaceMediaKind.IMAGE,image.media)
        assertEquals(WorkspaceMediaKind.VIDEO,video.media)
        assertEquals(WorkspaceMediaKind.AUDIO,audio.media)
        assertEquals(WorkspaceMediaKind.OTHER,folder.media)
        assertNull(mediaCarousel(list,folder))
        assertNull(mediaCarousel(list,unknown))
        val carousel=assertNotNull(mediaCarousel(list,video))
        assertEquals(listOf(image,video,audio),carousel.first)
        assertEquals(1,carousel.second)
        assertEquals("3.0 GB",workspaceByteSize(video.size))
        assertEquals("0 B",workspaceByteSize(0))
        assertEquals("1.0 KB",workspaceByteSize(1000))
        assertFalse(safeWorkspaceOpen("firmware.EXE"))
        assertFalse(safeWorkspaceOpen("install.apk"))
        assertTrue(safeWorkspaceOpen("save.zip"))
    }
}
