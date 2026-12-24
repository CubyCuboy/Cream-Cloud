package com.cremacloud.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import com.cremacloud.core.AccountBackupSummary
import com.cremacloud.core.CemuAccountImportPreview
import com.cremacloud.core.CemuAccountImportResult
import com.cremacloud.core.CemuSaves
import com.cremacloud.core.EmulatorInventory
import com.cremacloud.core.chooseCemuFolder
import com.cremacloud.core.tr
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch
import kotlin.math.roundToInt

/** Preserve source aspect and use high quality filtering rather than magnified hard pixels. */
@Composable
internal fun MiiPortrait(image:ImageBitmap, description:String?, modifier:Modifier=Modifier) {
    Canvas(modifier.semantics { description?.let { contentDescription=it } }) {
        if(image.width<=0 || image.height<=0)return@Canvas
        val scaling=minOf(size.width/image.width,size.height/image.height)
        val w=(image.width*scaling).roundToInt().coerceAtLeast(1)
        val h=(image.height*scaling).roundToInt().coerceAtLeast(1)
        drawImage(image,srcSize=IntSize(image.width,image.height),
            dstOffset=IntOffset(((size.width-w)/2).roundToInt(),((size.height-h)/2).roundToInt()),
            dstSize=IntSize(w,h),filterQuality=FilterQuality.High)
    }
}

@Composable
internal fun DirectAccountImportDialog(
    account:AccountBackupSummary,
    onClose:()->Unit,
    onImported:()->Unit={},
    onOpenLibrary:(()->Unit)?=null
) {
    val scope=rememberCoroutineScope()
    var inventory by remember(account.backupId){mutableStateOf<List<EmulatorInventory>?>(null)}
    var target by remember(account.backupId){mutableStateOf<String?>(null)}
    var source by remember(account.backupId){mutableStateOf(account.profiles.singleOrNull()?.id)}
    var refresh by remember(account.backupId){mutableIntStateOf(0)}
    var preview by remember(account.backupId){mutableStateOf<CemuAccountImportPreview?>(null)}
    var scanError by remember(account.backupId){mutableStateOf<String?>(null)}
    var error by remember(account.backupId){mutableStateOf<String?>(null)}
    var busy by remember(account.backupId){mutableStateOf(false)}
    var loadingPreview by remember(account.backupId){mutableStateOf(false)}
    var primary by remember(account.backupId){mutableStateOf(false)}
    var closed by remember(account.backupId){mutableStateOf(false)}
    var result by remember(account.backupId){mutableStateOf<CemuAccountImportResult?>(null)}
    LaunchedEffect(account.backupId, refresh) {
        inventory=null
        scanError=null
        try {
            val found=CemuSaves.inspect()
            inventory=found
            if(target==null)target=found.filter { it.install!=null }.singleOrNull()?.emulator?.name
                ?:found.filter { it.installed }.singleOrNull()?.emulator?.name
        } catch(c:CancellationException){throw c}
        catch(e:Exception){scanError=e.message?:tr("account_direct_no_target")}
    }
    val destination=inventory?.firstOrNull { it.emulator.name==target }
    val install=destination?.install
    LaunchedEffect(account.backupId,source,install?.rootId,refresh) {
        preview=null
        error=null
        closed=false
        primary=false
        loadingPreview=source!=null && install!=null
        try {
            val selected=source
            if(selected!=null && install!=null)preview=CemuSaves.previewAccountImport(install,account.backupId,selected)
        } catch(c:CancellationException){throw c}
        catch(e:Exception){error=e.message?:tr("account_direct_invalid")}
        finally {loadingPreview=false}
    }
    val plan = preview?.takeIf {
        install != null && it.backupId == account.backupId && it.sourceId == source &&
            it.install.rootId == install.rootId && it.install.emulator == install.emulator
    }
    val selectedProfile=account.profiles.singleOrNull { it.id==source }
    val soleAvatar=account.avatar.takeIf { account.profiles.singleOrNull()?.id==source }
    val sourcePortrait=plan?.portrait?:selectedProfile?.portrait?:soleAvatar
    val bitmap=remember(plan?.sourceFingerprint,source,sourcePortrait) {
        sourcePortrait?.let { decodeImagePreviewOrNull(it,"mii.png","image/png") }
    }

    AlertDialog(
        onDismissRequest={if(!busy)onClose()},
        title={Text(if(result!=null)tr("account_direct_finished")else tr("account_direct_title"))},
        text={
            Column(Modifier.fillMaxWidth().heightIn(max=510.dp).verticalScroll(rememberScrollState()),
                verticalArrangement=Arrangement.spacedBy(10.dp)) {
                Row(verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(10.dp)) {
                    if(bitmap!=null) MiiPortrait(bitmap,plan?.sourceName?:selectedProfile?.displayName?:account.accountName,Modifier.size(68.dp))
                    else InteriorGlyph(InteriorIcon.CUENTA,Modifier.size(40.dp),MaterialTheme.colorScheme.primary)
                    Column {
                        Text(plan?.sourceName?:selectedProfile?.displayName?:account.accountName,style=MaterialTheme.typography.titleMedium)
                        Text(account.title,style=MaterialTheme.typography.bodySmall)
                    }
                }
                val completed=result
                if(completed!=null) {
                    Text(tr(if(completed.primary)"account_direct_primary_done" else "account_direct_add_done",completed.profileId.uppercase()))
                    completed.settingsBackup?.let { Text(tr("account_direct_settings_backup",it),style=MaterialTheme.typography.bodySmall) }
                    Text(tr("account_direct_no_saves"),style=MaterialTheme.typography.bodySmall)
                } else {
                    Text(tr("account_direct_scope"))
                    if(account.profiles.isNotEmpty() && !busy) CemuChoice(tr("profile_from"),account.profiles.map {
                        it.id to "${it.displayName} · ${it.id.uppercase()}"
                    },source,portraits=account.profiles.associate { it.id to it.portrait }){source=it}
                    if(account.hasOtp||account.hasSeeprom||account.hasCerts)
                        Text(tr("profile_scope_online_ignored"),style=MaterialTheme.typography.bodySmall)
                    when {
                        scanError!=null->Text(scanError.orEmpty(),color=MaterialTheme.colorScheme.error)
                        inventory==null->LinearProgressIndicator(Modifier.fillMaxWidth())
                        inventory.orEmpty().isEmpty()->Text(tr("account_direct_no_target"))
                        !busy->CemuChoice(tr("account_direct_destination"),inventory.orEmpty().map {
                            it.emulator.name to (it.emulator.label + if(it.install==null) " · "+tr("account_direct_needs_folder") else "")
                        },target){target=it}
                    }
                    if(destination!=null) {
                        Text(install?.location?:tr("account_direct_no_target"),style=MaterialTheme.typography.bodySmall)
                        if(install==null || plan?.canMakePrimary==false) OutlinedButton(
                            enabled=!busy,
                            onClick={
                                busy=true
                                chooseCemuFolder { path->
                                    if(path==null){busy=false}
                                    else scope.launch {
                                        try { CemuSaves.configureFor(destination.emulator,path); refresh++ }
                                        catch(c:CancellationException){throw c}
                                        catch(e:Exception){error=e.message?:tr("account_direct_no_target")}
                                        finally{busy=false}
                                    }
                                }
                            }
                        ){Text(tr("account_direct_authorize_folder"))}
                    }
                    if(loadingPreview)LinearProgressIndicator(Modifier.fillMaxWidth())
                    if(plan!=null) {
                        Text(tr("account_direct_slot",plan.newProfileId.uppercase()),style=MaterialTheme.typography.titleSmall)
                        Text(tr("account_direct_current",plan.install.activeProfileId?.uppercase()
                            ?:tr("ui_no_disponible_9def5fe2")),style=MaterialTheme.typography.bodySmall)
                        Text(tr("account_direct_add_explanation"),style=MaterialTheme.typography.bodySmall)
                        Row(verticalAlignment=Alignment.CenterVertically) {
                            Checkbox(primary,{primary=it},enabled=plan.canMakePrimary && !busy && !plan.recoveryPending)
                            Text(tr("account_direct_make_primary"))
                        }
                        if(!plan.canMakePrimary) Text(tr("account_direct_primary_unavailable"),style=MaterialTheme.typography.bodySmall)
                        if(primary)Text(tr("account_direct_primary_warning"),color=MaterialTheme.colorScheme.primary,
                            style=MaterialTheme.typography.bodySmall)
                        Row(verticalAlignment=Alignment.CenterVertically) {
                            Checkbox(closed,{closed=it},enabled=!busy)
                            Text(tr("ui_cerre_5bbe9760",plan.install.emulator.label))
                        }
                        if(plan.recoveryPending) {
                            Text(tr("account_direct_recovery_pending"),color=MaterialTheme.colorScheme.error)
                            OutlinedButton(enabled=closed && !busy,onClick={
                                busy=true
                                scope.launch {
                                    try{CemuSaves.recoverAccountSelection(plan.install,true);refresh++}
                                    catch(c:CancellationException){throw c}
                                    catch(e:Exception){error=e.message?:tr("account_direct_no_recovery")}
                                    finally{busy=false}
                                }
                            }){Text(tr("account_direct_recover"))}
                        }
                    }
                    if(busy)LinearProgressIndicator(Modifier.fillMaxWidth())
                    error?.let { Text(it,color=MaterialTheme.colorScheme.error) }
                    if(onOpenLibrary!=null && !busy)OutlinedButton(onClick={onClose();onOpenLibrary()}) {
                        Text(tr("account_direct_open_library"))
                    }
                }
            }
        },
        confirmButton={
            if(result!=null) TextButton(onClick=onClose){Text(tr("ui_cerrar_4b0816bb"))}
            else TextButton(enabled=plan!=null && closed && !busy && !loadingPreview &&
                !plan.recoveryPending && (!primary || plan.canMakePrimary),onClick={
                val confirmed=plan?:return@TextButton
                busy=true
                error=null
                scope.launch {
                    try {
                        result=CemuSaves.importLocalAccount(confirmed,primary,true)
                        onImported()
                    } catch(c:CancellationException){throw c}
                    catch(e:Exception){error=e.message?:tr("account_direct_invalid")}
                    finally {busy=false}
                }
            }){Text(tr(if(primary)"account_direct_primary_action" else "account_direct_add_action"))}
        },
        dismissButton={if(result==null)TextButton(enabled=!busy,onClick=onClose){Text(tr("ui_cancelar_c111e0ab"))}}
    )
}
