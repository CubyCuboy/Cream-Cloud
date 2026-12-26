package com.cremacloud.ui

import androidx.compose.animation.Crossfade
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Image
import androidx.compose.foundation.focusable
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.*
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.cremacloud.core.*
import com.cremacloud.testtransfer.openSavedFile
import kotlinx.coroutines.launch

private fun fileIcon(file:WorkspaceFileEntry)=when {
    file.directory -> InteriorIcon.ARCHIVOS
    file.media==WorkspaceMediaKind.IMAGE -> InteriorIcon.GALERIA
    file.media==WorkspaceMediaKind.VIDEO -> InteriorIcon.VIDEO
    file.media==WorkspaceMediaKind.AUDIO -> InteriorIcon.REPRODUCIR
    else -> InteriorIcon.ARCHIVOS
}
private fun fileKind(file:WorkspaceFileEntry)=tr(when{
    file.directory -> "workspace_folder"
    file.media==WorkspaceMediaKind.IMAGE -> "workspace_image"
    file.media==WorkspaceMediaKind.VIDEO -> "workspace_video"
    file.media==WorkspaceMediaKind.AUDIO -> "workspace_audio"
    else -> "workspace_file"
})
private fun fileMetadata(file:WorkspaceFileEntry)=buildString {
    append(fileKind(file));append(" · ");append(workspaceByteSize(file.size))
    file.modified?.let{append(" · ");append(GoogleDrive.formatUploadTime(it))}
}

@Composable
internal fun WorkspaceFilesDialog(onClose:()->Unit){
    val colors=MaterialTheme.colorScheme
    var path by remember{mutableStateOf<List<WorkspaceFileEntry>>(emptyList())}
    var viewer by remember{mutableStateOf<Pair<List<WorkspaceFileEntry>,Int>?>(null)}
    var message by remember{mutableStateOf<String?>(null)}
    val listing by produceState<WorkspaceDirectory?>(null,path) {
        value=null
        value=listWorkspaceDirectory(path.map{it.id})
    }
    Dialog(onDismissRequest={if(viewer!=null)viewer=null else if(path.isNotEmpty())path=path.dropLast(1) else onClose()},
        properties=DialogProperties(usePlatformDefaultWidth=false)) {
        BoxWithConstraints(Modifier.fillMaxSize().padding(14.dp),contentAlignment=Alignment.Center) {
            GlassSurface(Modifier.widthIn(max=860.dp).fillMaxWidth().heightIn(max=maxHeight*.92f),containerColor=colors.surface){
                Column(Modifier.padding(14.dp),verticalArrangement=Arrangement.spacedBy(10.dp)) {
                    WorkspaceSectionHeader(tr("workspace_files_title"),path.lastOrNull()?.name?:"CreamCloud",InteriorIcon.ARCHIVOS,
                        onBack=if(path.isNotEmpty())({path=path.dropLast(1);message=null}) else null,actionIcon=InteriorIcon.DETENER,
                        actionLabel=tr("ui_cerrar_4b0816bb"),onAction=onClose)
                    val data=listing
                    if(data==null) Box(Modifier.fillMaxWidth().height(220.dp),contentAlignment=Alignment.Center){
                        Column(horizontalAlignment=Alignment.CenterHorizontally,verticalArrangement=Arrangement.spacedBy(10.dp)){
                            CircularProgressIndicator(Modifier.size(30.dp));Text(tr("workspace_loading_folder"))
                        }
                    } else if(!data.accessible) WorkspaceEmptyState(tr("workspace_folder_unavailable"),tr("workspace_folder_grant"),InteriorIcon.ARCHIVOS,Modifier.height(230.dp))
                    else if(data.entries.isEmpty()) WorkspaceEmptyState(tr("workspace_folder_empty"),tr("workspace_folder_empty_detail"),InteriorIcon.ARCHIVOS,Modifier.height(230.dp))
                    else {
                        Text(tr("ui_elementos_672575b5",data.entries.size),style=MaterialTheme.typography.labelMedium,color=colors.onSurfaceVariant)
                        if(data.truncated) Text(tr("workspace_listing_limit"),style=MaterialTheme.typography.bodySmall,color=colors.onSurfaceVariant)
                        LazyColumn(Modifier.fillMaxWidth().weight(1f,fill=false),verticalArrangement=Arrangement.spacedBy(5.dp)){
                            items(data.entries,key={it.id}){file->
                                PreferenceLink(file.name,fileMetadata(file),fileIcon(file)){
                                    message=null
                                    if(file.directory) path=path+file
                                    else {
                                        val media=mediaCarousel(data.entries,file)
                                        if(media!=null)viewer=media
                                        else if(!safeWorkspaceOpen(file.name))message=tr("workspace_open_blocked")
                                        else if(file.location==null||!openSavedFile(file.location))message=tr("workspace_open_failed")
                                    }
                                }
                            }
                        }
                    }
                    message?.let { Text(it,color=colors.error,style=MaterialTheme.typography.bodySmall) }
                }
            }
        }
    }
    viewer?.let{ WorkspaceMediaViewer(it.first,it.second){viewer=null} }
}

private sealed interface WorkspacePreview {
    data object Loading:WorkspacePreview
    data object Unavailable:WorkspacePreview
    data class Ready(val image:ImageBitmap):WorkspacePreview
}

/** One pager for the actual selected folder or history filter; no duplicated decoder or file copy. */
@Composable
internal fun WorkspaceMediaViewer(files:List<WorkspaceFileEntry>,start:Int,onClose:()->Unit){
    if(files.isEmpty()||start !in files.indices)return
    val colors=MaterialTheme.colorScheme
    val pager=rememberPagerState(initialPage=start){files.size}
    val scope=rememberCoroutineScope()
    val reduce=LocalReducedMotion.current
    var message by remember{mutableStateOf<String?>(null)}
    val cache=remember{linkedMapOf<String,ImageBitmap>()}
    val focus=remember{FocusRequester()}
    fun move(delta:Int) {
        val target=(pager.currentPage+delta).coerceIn(files.indices)
        if(target!=pager.currentPage)scope.launch{if(reduce)pager.scrollToPage(target) else pager.animateScrollToPage(target)}
    }
    Dialog(onDismissRequest=onClose,properties=DialogProperties(usePlatformDefaultWidth=false)){
        BoxWithConstraints(Modifier.fillMaxSize().padding(14.dp),contentAlignment=Alignment.Center){
            val h=(maxHeight*.58f).coerceIn(150.dp,540.dp)
            GlassSurface(Modifier.widthIn(max=980.dp).fillMaxWidth(),containerColor=colors.surface){
                Column(Modifier.padding(14.dp).focusRequester(focus).onPreviewKeyEvent { event ->
                    if(event.type!=KeyEventType.KeyDown)false else when(event.key) {
                        Key.DirectionLeft->{move(-1);true}
                        Key.DirectionRight->{move(1);true}
                        Key.Escape->{onClose();true}
                        else->false
                    }
                }.focusable(),verticalArrangement=Arrangement.spacedBy(10.dp)){
                    LaunchedEffect(Unit){focus.requestFocus()}
                    val file=files[pager.currentPage.coerceIn(files.indices)]
                    WorkspaceSectionHeader(file.name,fileMetadata(file),fileIcon(file),actionIcon=InteriorIcon.DETENER,
                        actionLabel=tr("ui_cerrar_4b0816bb"),onAction=onClose)
                    HorizontalPager(state=pager,modifier=Modifier.fillMaxWidth().height(h).clipToBounds(),key={files[it].id},
                        userScrollEnabled=files.size>1,beyondViewportPageCount=1){index->
                        val item=files[index]
                        val preview by produceState<WorkspacePreview>(WorkspacePreview.Loading,item.id,item.location){
                            val cached=cache[item.id]
                            if(cached!=null)value=WorkspacePreview.Ready(cached)
                            else {
                                val image=loadWorkspaceImage(item)
                                if(image!=null){
                                    cache[item.id]=image
                                    while(cache.size>3)cache.remove(cache.keys.first())
                                    value=WorkspacePreview.Ready(image)
                                }else value=WorkspacePreview.Unavailable
                            }
                        }
                        Box(Modifier.fillMaxSize().padding(4.dp).background(colors.surfaceContainerLow,materialShape(MaterialTheme.shapes.medium)),
                            contentAlignment=Alignment.Center){
                            Crossfade(preview,animationSpec=tween(if(reduce)0 else 200),label="mediaPreview"){ state->
                                when(state){
                                    WorkspacePreview.Loading -> Column(horizontalAlignment=Alignment.CenterHorizontally,verticalArrangement=Arrangement.spacedBy(9.dp)){
                                        InteriorGlyph(fileIcon(item),Modifier.size(42.dp),colors.primary)
                                        CircularProgressIndicator(Modifier.size(25.dp))
                                        Text(tr("workspace_preview_loading",fileKind(item)),style=MaterialTheme.typography.bodySmall)
                                    }
                                    WorkspacePreview.Unavailable -> Column(horizontalAlignment=Alignment.CenterHorizontally,verticalArrangement=Arrangement.spacedBy(8.dp)){
                                        InteriorGlyph(fileIcon(item),Modifier.size(72.dp),colors.primary)
                                        Text(fileKind(item),style=MaterialTheme.typography.titleMedium,fontWeight=FontWeight.Bold)
                                        Text(tr(if(item.media==WorkspaceMediaKind.IMAGE)"workspace_preview_unavailable" else "workspace_external_player"),
                                            style=MaterialTheme.typography.bodySmall,color=colors.onSurfaceVariant,modifier=Modifier.padding(horizontal=16.dp))
                                    }
                                    is WorkspacePreview.Ready -> Image(state.image,contentDescription=item.name,modifier=Modifier.fillMaxSize(),contentScale=ContentScale.Fit)
                                }
                            }
                        }
                    }
                    Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(8.dp),verticalAlignment=Alignment.CenterVertically){
                        OutlinedButton(onClick={move(-1)},enabled=pager.currentPage>0){Text(tr("ui_anterior_d97f1097"))}
                        Text("${pager.currentPage+1} / ${files.size}",modifier=Modifier.weight(1f),style=MaterialTheme.typography.labelMedium)
                        OutlinedButton(onClick={move(1)},enabled=pager.currentPage<files.lastIndex){Text(tr("ui_siguiente_c4d83a3b"))}
                    }
                    Button(onClick={
                        message=if(file.location!=null&&safeWorkspaceOpen(file.name)&&openSavedFile(file.location))null else tr("workspace_open_failed")
                    },modifier=Modifier.fillMaxWidth(),enabled=file.location!=null&&safeWorkspaceOpen(file.name)){
                        InteriorGlyph(fileIcon(file),Modifier.size(20.dp))
                        Spacer(Modifier.width(8.dp));Text(tr("workspace_open_external"))
                    }
                    message?.let{Text(it,color=colors.error,style=MaterialTheme.typography.bodySmall)}
                }
            }
        }
    }
}
