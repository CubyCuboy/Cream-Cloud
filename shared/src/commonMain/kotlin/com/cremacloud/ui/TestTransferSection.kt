package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import com.cremacloud.ui.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import com.cremacloud.ui.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cremacloud.core.DeviceType
import com.cremacloud.core.notifyAndroid
import com.cremacloud.core.showDesktopNotification
import com.cremacloud.testtransfer.OutboxFileSummary
import com.cremacloud.core.GoogleDrive
import com.cremacloud.testtransfer.PeerTransport
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.canOpenSavedFile
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
import com.cremacloud.testtransfer.openSavedFile

fun formatByteSize(bytes:Int):String = formatByteSize(bytes.toLong())

/** Decimal byte units shared by histories and live transfers; never label bits as bytes. */
fun formatByteSize(bytes:Long):String {
    val value=bytes.coerceAtLeast(0L)
    val units=listOf("B","KB","MB","GB","TB","PB","EB")
    var scale=1L
    var unit=0
    while(unit<units.lastIndex && value/scale>=1000) { scale*=1000;unit++ }
    if(unit==0)return "$value B"
    return "${value/scale}.${(value%scale)/(scale/10)} ${units[unit]}"
}

@Composable
fun ClientTestTransferSection(
    isConnectionVerified: Boolean,
    canTransferFiles: Boolean,
    mutualVerified: Boolean,
    isTransferring: Boolean,
    transferBanner: String?,
    onPickAndUpload: () -> Unit
) {
    Surface(
        color = if (isConnectionVerified) {
            MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.35f)
        } else {
            MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
        },
        shape = RoundedCornerShape(16.dp),
        border = androidx.compose.foundation.BorderStroke(
            1.dp,
            if (isConnectionVerified) MaterialTheme.colorScheme.primary.copy(alpha = 0.2f) else MaterialTheme.colorScheme.outlineVariant
        ),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = tr("ui_transferencia_de_archivos_e_4e672de8"),
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.Bold,
                    color = MaterialTheme.colorScheme.onSurface
                )
                if (isConnectionVerified) {
                    PulsingLiveDot(color = MaterialTheme.colorScheme.tertiary)
                }
            }

            when {
                !isConnectionVerified -> {
                    Text(
                        text = tr("ui_conectate_mediante_cable_usb_9e11e6fd"),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                !mutualVerified -> {
                    Surface(
                        color = MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.4f),
                        shape = RoundedCornerShape(10.dp),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Text(
                            text = tr("ui_esperando_confirmacion_del_dispositivo_8baf941b"),
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onPrimaryContainer,
                            modifier = Modifier.padding(10.dp)
                        )
                    }
                }
                else -> {
                    Button(
                        onClick = onPickAndUpload,
                        enabled = canTransferFiles && !isTransferring,
                        shape = RoundedCornerShape(12.dp),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Text(
                            if (isTransferring) "Transfiriendo..." else tr("ui_enviar_imagen_o_archivo_14f616b0"),
                            fontWeight = FontWeight.SemiBold
                        )
                    }

                    if (transferBanner != null) {
                        Text(
                            text = transferBanner,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.primary
                        )
                    }

                    if (isTransferring) {
                        Column(
                            verticalArrangement = Arrangement.spacedBy(4.dp),
                            modifier = Modifier.fillMaxWidth()
                        ) {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                CircularProgressIndicator(
                                    modifier = Modifier.size(16.dp),
                                    strokeWidth = 2.dp,
                                    color = MaterialTheme.colorScheme.primary
                                )
                                Text(
                                    text = tr("ui_transfiriendo_archivo_con_cremacloud_4b8e8c1c"),
                                    style = MaterialTheme.typography.bodySmall,
                                    fontWeight = FontWeight.Medium,
                                    color = MaterialTheme.colorScheme.primary
                                )
                            }
                            LinearProgressIndicator(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(6.dp)
                                    .clip(RoundedCornerShape(50)),
                                color = MaterialTheme.colorScheme.primary,
                                trackColor = MaterialTheme.colorScheme.primaryContainer
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
fun ServerTestTransferSection(
    isServerRunning: Boolean,
    hasVerifiedPeer: Boolean,
    outboxFiles: List<OutboxFileSummary>,
    receivedFiles: List<TransferredFileRecord>,
    onShareFileForClients: () -> Unit
) {
    Surface(
        color = if (hasVerifiedPeer) {
            MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.35f)
        } else {
            MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
        },
        shape = RoundedCornerShape(16.dp),
        border = androidx.compose.foundation.BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = tr("ui_transferencia_de_archivos_4fa3b7fc"),
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold
                    )
                    Text(
                        text = tr("ui_compartidos_recibidos_c07fcaa2", outboxFiles.size, receivedFiles.size),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Button(
                    onClick = onShareFileForClients,
                    enabled = isServerRunning && hasVerifiedPeer,
                    shape = RoundedCornerShape(10.dp)
                ) {
                    Text(tr("ui_compartir_archivo_d12908bd"))
                }
            }

            if (outboxFiles.isNotEmpty()) {
                outboxFiles.forEach { staged ->
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        DeviceGlyph(
                            deviceType = DeviceType.WINDOWS_CEMU,
                            modifier = Modifier.size(26.dp),
                            tint = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Text(
                            text = tr("ui_listo_para_cliente_6155f6d0", staged.filename, formatByteSize(staged.sizeBytes)),
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.weight(1f)
                        )
                    }
                }
            }

            receivedFiles.forEach { record ->
                TransferredFileCard(record)
            }
        }
    }
}

@Composable
fun TransferredFileCard(
    record: TransferredFileRecord,
    showTechnical: Boolean = true,
    onRemoveFromHistory: (() -> Unit)? = null,
    onDeleteFile: (() -> Unit)? = null,
    onOpenMedia:(()->Unit)?=null
) {
    val preview = remember(record.id, record.previewBytes) {
        val bytes = record.previewBytes
        if (bytes != null) decodeImagePreviewOrNull(bytes, record.filename, record.mimeType) else null
    }
    val canOpen = remember { canOpenSavedFile() }
    val originType = record.originDeviceType()
    val sourceColor = deviceAccent(originType)
    val savedPath = record.savedPath
    val open: (() -> Unit)? = onOpenMedia ?: if (canOpen && savedPath != null && com.cremacloud.core.safeWorkspaceOpen(record.filename)) {
        {
            if (!openSavedFile(savedPath)) {
                val message = tr("ui_no_hay_una_aplicacion_4b0095a7", record.filename, record.mimeType)
                notifyAndroid(tr("ui_no_se_pudo_abrir_03ce783e"), message)
                showDesktopNotification(tr("ui_no_se_pudo_abrir_03ce783e"), message, null)
            }
        }
    } else null

    AnimatedVisibility(
        visible = true,
        enter = fadeIn() + expandVertically(),
        exit = fadeOut() + shrinkVertically()
    ) {
        Surface(
            color = lerp(MaterialTheme.colorScheme.surface, sourceColor, .10f),
            shape = materialShape(RoundedCornerShape(14.dp)),
            border = androidx.compose.foundation.BorderStroke(1.dp, sourceColor.copy(alpha = 0.42f)),
            modifier = Modifier
                .fillMaxWidth()
                .animateContentSize()
        ) {
            Column(Modifier.padding(horizontal = 11.dp, vertical = 8.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                Row(
                    modifier = Modifier.fillMaxWidth().then(if(open!=null) Modifier.workspaceClickable(onClick=open) else Modifier).padding(vertical = 3.dp),
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    if (preview != null) {
                        Image(
                            bitmap = preview,
                            contentDescription = record.filename,
                            contentScale = ContentScale.Crop,
                            modifier = Modifier
                                .size(56.dp)
                                .clip(RoundedCornerShape(10.dp))
                        )
                    } else {
                        Box(
                            contentAlignment = Alignment.Center,
                            modifier = Modifier
                                .size(56.dp)
                                .clip(RoundedCornerShape(10.dp))
                                .background(MaterialTheme.colorScheme.surfaceVariant)
                        ) {
                            val glyph=when(com.cremacloud.core.mediaKind(record.filename,record.mimeType)){
                                com.cremacloud.core.WorkspaceMediaKind.IMAGE->InteriorIcon.GALERIA
                                com.cremacloud.core.WorkspaceMediaKind.VIDEO->InteriorIcon.VIDEO
                                com.cremacloud.core.WorkspaceMediaKind.AUDIO->InteriorIcon.REPRODUCIR
                                else -> null
                            }
                            if(glyph!=null)InteriorGlyph(glyph,Modifier.size(30.dp),sourceColor)
                            else DeviceGlyph(deviceType=originType,modifier=Modifier.size(32.dp),tint=sourceColor)
                        }
                    }
                    Column(
                        modifier = Modifier.weight(1f).heightIn(min = 40.dp),
                        verticalArrangement = Arrangement.spacedBy(3.dp)
                    ) {
                        Text(
                            text = record.filename,
                            style = MaterialTheme.typography.labelLarge,
                            fontWeight = FontWeight.Bold,
                            color = MaterialTheme.colorScheme.onSurface
                        )
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            Text(
                                text = when {
                                    record.direction == TransferDirection.STAGED_ON_SERVER -> tr("ui_compartido_para_descarga_8be48237")
                                    record.transport == PeerTransport.DRIVE -> if (record.direction == TransferDirection.SENT_TO_SERVER) tr("ui_subido_9b985413") else tr("ui_descargado_13f9635d")
                                    showTechnical && record.direction == TransferDirection.SENT_TO_SERVER -> tr("ui_enviado_8fd437d0")
                                    showTechnical -> record.direction.labelEs
                                    else -> record.storageCategory ?: tr("ui_archivo_6a2262aa")
                                },
                                style = MaterialTheme.typography.bodySmall,
                                fontWeight = FontWeight.SemiBold,
                                color = MaterialTheme.colorScheme.primary
                            )
                            TransportBadge(record.transport)
                        }
                        if (record.peerDeviceName != null) {
                            Text(
                                text = originType.displayName(record.peerDeviceName),
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant
                            )
                        }
                        Text(
                            text = buildString {
                                append(formatByteSize(record.sizeBytes))
                                append(" · ")
                                if(record.sentAtUtc!=null) append(tr("ui_enviado_8fd437d0")+" "+GoogleDrive.formatUploadTime(record.sentAtUtc))
                                if(record.sentAtUtc!=null && record.receivedAtUtc!=null)append(" · ")
                                if(record.receivedAtUtc!=null) append(tr("ui_recibido_a66d6604")+" "+GoogleDrive.formatUploadTime(record.receivedAtUtc))
                                if(record.sentAtUtc==null && record.receivedAtUtc==null)append(GoogleDrive.formatUploadTime(record.timestamp))
                                record.elapsedMillis?.let { append(" · "+(it/1000).toString()+" s") }
                                if (showTechnical && record.transport != PeerTransport.DRIVE) {
                                    append(if (record.sha256Valid) tr("ui_sha_verificado_348c77bb") else tr("ui_sin_verificacion_5eb9743b"))
                                }
                            },
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
                TransferRecordActions(onPrimary = open, onHide = onRemoveFromHistory, onDelete = onDeleteFile)
            }
        }
    }
}

private val TransferredFileRecord.originIsClient: Boolean
    get() = direction == TransferDirection.RECEIVED_FROM_CLIENT || direction == TransferDirection.SENT_TO_SERVER

private fun TransferredFileRecord.originDeviceType(): DeviceType =
    peerDeviceType?.let { DeviceType.fromWire(it) }
        ?: if (originIsClient) DeviceType.ANDROID_CEMU else DeviceType.WINDOWS_CEMU

@Composable
private fun TransportBadge(transport: PeerTransport?) {
    if (transport == null) return
    val (label, container, content) = when (transport) {
        PeerTransport.USB -> Triple(
            transport.shortLabel,
            MaterialTheme.colorScheme.tertiaryContainer,
            MaterialTheme.colorScheme.onTertiaryContainer
        )
        PeerTransport.DRIVE -> Triple(
            transport.shortLabel,
            MaterialTheme.colorScheme.primaryContainer,
            MaterialTheme.colorScheme.onPrimaryContainer
        )
        PeerTransport.LAN -> Triple(
            transport.shortLabel,
            MaterialTheme.colorScheme.secondaryContainer,
            MaterialTheme.colorScheme.onSecondaryContainer
        )
    }
    Surface(
        color = container,
        shape = RoundedCornerShape(6.dp)
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelSmall,
            fontWeight = FontWeight.Bold,
            color = content,
            modifier = Modifier.padding(horizontal = 6.dp, vertical = 2.dp)
        )
    }
}

@Composable
private fun PulsingLiveDot(
    color: Color,
    modifier: Modifier = Modifier
) {
    val infiniteTransition = rememberInfiniteTransition(label = "pulsingDot")
    val alpha by infiniteTransition.animateFloat(
        initialValue = 0.4f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(
            animation = tween(900, easing = FastOutSlowInEasing),
            repeatMode = RepeatMode.Reverse
        ),
        label = "pulseAlpha"
    )
    val scale by infiniteTransition.animateFloat(
        initialValue = 0.85f,
        targetValue = 1.15f,
        animationSpec = infiniteRepeatable(
            animation = tween(900, easing = FastOutSlowInEasing),
            repeatMode = RepeatMode.Reverse
        ),
        label = "pulseScale"
    )
    Box(
        modifier = modifier
            .size(10.dp)
            .scale(scale)
            .background(color.copy(alpha = alpha), CircleShape)
    )
}

internal fun deviceAccent(deviceType: DeviceType, local: Boolean = false): Color =
    when (deviceType) {
        DeviceType.ANDROID_CEMU -> if (local) Color(0xFF287252) else Color(0xFF7752A7)
        DeviceType.ANDROID_TABLET -> Color(0xFF147C82)
        DeviceType.WIIU_APP, DeviceType.WIIU_PLUGIN -> Color(0xFF2D72B8)
        DeviceType.WINDOWS_CEMU -> Color(0xFFB86021)
    }

@Composable
fun DeviceGlyph(
    deviceType: DeviceType,
    modifier: Modifier = Modifier,
    tint: Color = MaterialTheme.colorScheme.onSurfaceVariant
) {
    when (deviceType) {
        DeviceType.WIIU_APP, DeviceType.WIIU_PLUGIN -> WiiUWordmark(modifier, tint)
        DeviceType.WINDOWS_CEMU -> InteriorGlyph(InteriorIcon.PC, modifier, tint)
        DeviceType.ANDROID_CEMU -> InteriorGlyph(InteriorIcon.CELULAR, modifier, tint)
        DeviceType.ANDROID_TABLET -> InteriorGlyph(InteriorIcon.TABLET, modifier, tint)
    }
}
