package com.cremacloud.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cremacloud.core.tr
import com.cremacloud.testtransfer.ControlledTransfer
import com.cremacloud.testtransfer.ControlledTransferState
import com.cremacloud.testtransfer.TransferControlAction

internal fun controlledMatchesLegacy(rows: List<ControlledTransfer>, name: String, download: Boolean, link: String): Boolean =
    rows.any { it.active && it.download == download && it.name == name && it.link.equals(link, ignoreCase = true) }

internal fun visibleTransferActions(transfer: ControlledTransfer): List<TransferControlAction> =
    listOf(TransferControlAction.PRIORITIZE, TransferControlAction.PAUSE, TransferControlAction.RESUME, TransferControlAction.CANCEL)
        .filter { it in transfer.available }

internal fun controlledStateLabel(state: ControlledTransferState): String = tr(when (state) {
    ControlledTransferState.QUEUED -> "transfer_control_queued"
    ControlledTransferState.RUNNING -> "transfer_control_running"
    ControlledTransferState.PAUSING -> "transfer_control_pausing"
    ControlledTransferState.PAUSED -> "transfer_control_paused"
    ControlledTransferState.RECONNECTING -> "transfer_control_reconnecting"
    ControlledTransferState.CANCELLING -> "transfer_control_cancelling"
})

private fun transferActionLabel(action: TransferControlAction): String = tr(when (action) {
    TransferControlAction.PRIORITIZE -> "transfer_control_prioritize"
    TransferControlAction.PAUSE -> "transfer_control_pause"
    TransferControlAction.RESUME -> "transfer_control_resume"
    TransferControlAction.CANCEL -> "transfer_control_cancel"
})

private fun formatControlledSize(bytes: Long): String = when {
    bytes >= 1048576 -> "${(bytes / 104858L) / 10.0} MiB"
    bytes >= 1024 -> "${(bytes / 102L) / 10.0} KiB"
    else -> "$bytes B"
}

private fun formatControlledDuration(millis: Long): String {
    val seconds = millis.coerceAtLeast(0L) / 1000
    return "${seconds / 60}:${(seconds % 60).toString().padStart(2, '0')}"
}

@Composable
private fun TransferActionGlyph(action: TransferControlAction) {
    val tint = LocalContentColor.current
    Canvas(Modifier.size(16.dp)) {
        val w=size.width;val h=size.height;val stroke=w*.13f
        fun line(x1:Float,y1:Float,x2:Float,y2:Float) =
            drawLine(tint,Offset(w*x1,h*y1),Offset(w*x2,h*y2),stroke,StrokeCap.Round)
        when(action) {
            TransferControlAction.PAUSE -> {
                drawRect(tint,Offset(w*.23f,h*.16f),Size(w*.18f,h*.68f))
                drawRect(tint,Offset(w*.59f,h*.16f),Size(w*.18f,h*.68f))
            }
            TransferControlAction.RESUME -> drawPath(Path().apply {
                moveTo(w*.23f,h*.12f);lineTo(w*.86f,h*.5f);lineTo(w*.23f,h*.88f);close()
            },tint)
            TransferControlAction.CANCEL -> { line(.22f,.22f,.78f,.78f);line(.78f,.22f,.22f,.78f) }
            TransferControlAction.PRIORITIZE -> {
                line(.5f,.17f,.5f,.86f);line(.21f,.48f,.5f,.17f);line(.79f,.48f,.5f,.17f)
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun ControlledTransferCard(
    transfer: ControlledTransfer,
    onControl: (String, TransferControlAction) -> Unit,
    detailed: Boolean = true
) {
    val scheme = MaterialTheme.colorScheme
    val fraction=transfer.sample?.fraction
    val status=controlledStateLabel(transfer.state)
    val actions=visibleTransferActions(transfer)
    Surface(
        modifier=Modifier.fillMaxWidth(),
        shape=RoundedCornerShape(12.dp),
        color=scheme.surface,
        contentColor=scheme.onSurface,
        border=BorderStroke(1.dp,scheme.outlineVariant)
    ) {
        Column(Modifier.padding(10.dp),verticalArrangement=Arrangement.spacedBy(6.dp)) {
            Row(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(8.dp),
                verticalAlignment=Alignment.CenterVertically) {
                Surface(shape=RoundedCornerShape(9.dp),color=scheme.secondaryContainer) {
                    Box(Modifier.size(36.dp),contentAlignment=Alignment.Center) {
                        InteriorGlyph(if(transfer.download) InteriorIcon.RECIBIDOS else InteriorIcon.ENVIADOS,
                            Modifier.size(21.dp),scheme.onSecondaryContainer)
                    }
                }
                Column(Modifier.weight(1f),verticalArrangement=Arrangement.spacedBy(2.dp)) {
                    Text(transfer.name,style=MaterialTheme.typography.titleSmall,fontWeight=FontWeight.SemiBold)
                    Text("${transfer.link} · ${if (transfer.download) tr("ui_recibidos_79e752e3") else tr("ui_envios_7b22336d")}",
                        style=MaterialTheme.typography.bodySmall,color=scheme.onSurfaceVariant)
                }
                Text(fraction?.let {"${(it*100).toInt()}%"} ?: status,
                    style=MaterialTheme.typography.labelLarge,color=scheme.primary)
            }
            if(fraction!=null) LinearProgressIndicator(progress={fraction},modifier=Modifier.fillMaxWidth())
            else if(transfer.state==ControlledTransferState.RUNNING || transfer.state==ControlledTransferState.RECONNECTING)
                LinearProgressIndicator(Modifier.fillMaxWidth())
            FlowRow(Modifier.fillMaxWidth(),horizontalArrangement=Arrangement.spacedBy(8.dp),
                verticalArrangement=Arrangement.spacedBy(2.dp)) {
                Text(status,style=MaterialTheme.typography.labelMedium,color=scheme.primary)
                if(transfer.priority) Text(tr("transfer_control_priority_active"),
                    style=MaterialTheme.typography.labelMedium,fontWeight=FontWeight.Bold,color=scheme.primary)
                transfer.elapsedMillis?.let {Text(tr("transfer_control_elapsed",formatControlledDuration(it)),
                    style=MaterialTheme.typography.bodySmall,color=scheme.onSurfaceVariant)}
                transfer.sample?.let {sample ->
                    val text=sample.total?.let {"${formatControlledSize(sample.bytes)} / ${formatControlledSize(it)}"}
                        ?: formatControlledSize(sample.bytes)
                    Text(text,style=MaterialTheme.typography.bodySmall,color=scheme.onSurfaceVariant)
                }
            }
            if(detailed) {
                Text("${tr("ui_origen_0285f6d3")}: ${hideLanAddresses(transfer.origin)}",
                    style=MaterialTheme.typography.bodySmall,color=scheme.onSurfaceVariant)
                Text("${tr("ui_destino_bd2fd927")}: ${hideLanAddresses(transfer.destination)}",
                    style=MaterialTheme.typography.bodySmall,color=scheme.onSurfaceVariant)
            }
            if(actions.isNotEmpty()) FlowRow(Modifier.fillMaxWidth(),
                horizontalArrangement=Arrangement.spacedBy(6.dp),verticalArrangement=Arrangement.spacedBy(4.dp)) {
                actions.forEach { action ->
                    androidx.compose.material3.OutlinedButton(onClick={ onControl(transfer.id,action) }) {
                        TransferActionGlyph(action)
                        Text(transferActionLabel(action),Modifier.padding(start=5.dp))
                    }
                }
            }
        }
    }
}
