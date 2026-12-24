package com.cremacloud.core
import java.nio.file.Files
import kotlin.test.*
class WorkspacePathTest {
    @Test fun workspaceChildrenStayInAuthorizedDirectory(){
        val root=Files.createTempDirectory("cream-workspace").toFile()
        try{
            val file=root.resolve("sample.png").apply{writeText("test")}
            assertEquals(file.canonicalFile,safeWorkspaceChild(root,root,"sample.png"))
            assertNull(safeWorkspaceChild(root,root,".."))
            assertNull(safeWorkspaceChild(root,root,"../sample.png"))
            assertNull(safeWorkspaceChild(root,root,"sample:stream"))
            assertNull(safeWorkspaceChild(root,root,".config"))
            assertNull(safeWorkspaceChild(root,root,"not-found"))
        }finally{root.resolve("sample.png").delete();root.delete()}
    }
}
