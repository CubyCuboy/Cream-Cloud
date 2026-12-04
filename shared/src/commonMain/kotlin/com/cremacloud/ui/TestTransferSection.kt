package com.cremacloud.ui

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
import com.cremacloud.testtransfer.PeerTransport
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.canOpenSavedFile
import com.cremacloud.testtransfer.decodeImagePreviewOrNull
import com.cremacloud.testtransfer.openSavedFile

fun formatByteSize(bytes: Int): String {
    return when {
        bytes < 1024 -> "$bytes B"
        bytes < 1024 * 1024 -> "${bytes / 1024} KB"
        else -> "${bytes / (1024 * 1024)} MB"
    }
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
                    text = "Transferencia de archivos e imágenes",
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
                        text = "Conéctate mediante Cable USB o LAN para enviar y recibir archivos.",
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
                            text = "⏳ Esperando confirmación del dispositivo remoto...",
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
                            if (isTransferring) "Transfiriendo..." else "⇄ Enviar imagen o archivo",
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
                                    text = "Transfiriendo archivo con CremaCloud...",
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
                        text = "Transferencia de archivos",
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold
                    )
                    Text(
                        text = "Compartidos: ${outboxFiles.size} · Recibidos: ${receivedFiles.size}",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                Button(
                    onClick = onShareFileForClients,
                    enabled = isServerRunning && hasVerifiedPeer,
                    shape = RoundedCornerShape(10.dp)
                ) {
                    Text("Compartir archivo")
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
                            text = "Listo para cliente: ${staged.filename} (${formatByteSize(staged.sizeBytes)})",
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
    onDeleteFile: (() -> Unit)? = null
) {
    val preview = remember(record.id, record.previewBytes) {
        val bytes = record.previewBytes
        if (bytes != null) decodeImagePreviewOrNull(bytes, record.filename, record.mimeType) else null
    }
    val canOpen = remember { canOpenSavedFile() }
    val originType = record.originDeviceType()
    val sourceColor = deviceAccent(originType)

    AnimatedVisibility(
        visible = true,
        enter = fadeIn() + expandVertically(),
        exit = fadeOut() + shrinkVertically()
    ) {
        Surface(
            color = lerp(MaterialTheme.colorScheme.surface, sourceColor, .10f),
            shape = RoundedCornerShape(14.dp),
            border = androidx.compose.foundation.BorderStroke(1.dp, sourceColor.copy(alpha = 0.42f)),
            modifier = Modifier
                .fillMaxWidth()
                .animateContentSize()
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Row(
                    modifier = Modifier.padding(10.dp),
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
                            DeviceGlyph(
                                deviceType = originType,
                                modifier = Modifier.size(32.dp),
                                tint = sourceColor
                            )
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
                                text = if (showTechnical) record.direction.labelEs else record.storageCategory ?: "Archivo",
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
                            text = if (showTechnical) {
                                "${formatByteSize(record.sizeBytes)} · ${if (record.sha256Valid) "SHA-256 verificado" else "Sin verificación"} · ${record.timestamp}"
                            } else {
                                formatByteSize(record.sizeBytes)
                            },
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                    if (canOpen && record.savedPath != null) {
                        Button(
                            onClick = {
                                val opened = openSavedFile(record.savedPath)
                                if (!opened) {
                                    notifyAndroid(
                                        "No se pudo abrir el archivo",
                                        "'${record.filename}' — ninguna aplicación instalada puede abrir este formato (${record.mimeType})."
                                    )
                                    showDesktopNotification(
                                        "No se pudo abrir el archivo",
                                        "'${record.filename}' — no hay ninguna aplicación asociada a este formato.",
                                        null
                                    )
                                }
                            },
                            shape = RoundedCornerShape(8.dp)
                        ) {
                            Text("Abrir")
                        }
                    }
                }
                if (onRemoveFromHistory != null || onDeleteFile != null) {
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(start = 10.dp, end = 10.dp, bottom = 6.dp),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        onRemoveFromHistory?.let {
                            TextButton(onClick = it, modifier = Modifier.weight(1f)) {
                                Text("Quitar de vista", style = MaterialTheme.typography.labelSmall)
                            }
                        }
                        onDeleteFile?.let {
                            TextButton(onClick = it, modifier = Modifier.weight(1f)) {
                                Text("Eliminar por completo", style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.error)
                            }
                        }
                    }
                }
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
    Canvas(modifier = modifier) {
        val stroke = size.minDimension * 0.08f
        when (deviceType) {
            DeviceType.ANDROID_CEMU, DeviceType.ANDROID_TABLET -> {
                val w = size.width * if (deviceType == DeviceType.ANDROID_TABLET) 0.78f else 0.52f
                val h = size.height * 0.85f
                val x = (size.width - w) / 2
                val y = (size.height - h) / 2
                drawRoundRect(
                    color = tint,
                    topLeft = Offset(x, y),
                    size = Size(w, h),
                    cornerRadius = CornerRadius(w * 0.2f),
                    style = Stroke(width = stroke)
                )
                drawCircle(
                    color = tint,
                    radius = stroke * 0.8f,
                    center = Offset(size.width / 2, y + h * 0.88f)
                )
            }
            DeviceType.WINDOWS_CEMU -> {
                val w = size.width * 0.85f
                val h = size.height * 0.6f
                val x = (size.width - w) / 2
                val y = size.height * 0.12f
                drawRoundRect(
                    color = tint,
                    topLeft = Offset(x, y),
                    size = Size(w, h),
                    cornerRadius = CornerRadius(w * 0.08f),
                    style = Stroke(width = stroke)
                )
                drawLine(
                    color = tint,
                    start = Offset(size.width * 0.25f, y + h + stroke * 1.5f),
                    end = Offset(size.width * 0.75f, y + h + stroke * 1.5f),
                    strokeWidth = stroke
                )
            }
            DeviceType.WIIU_PLUGIN -> {
                val w = size.width * 0.9f
                val h = size.height * 0.55f
                val x = (size.width - w) / 2
                val y = (size.height - h) / 2
                drawRoundRect(
                    color = tint,
                    topLeft = Offset(x, y),
                    size = Size(w, h),
                    cornerRadius = CornerRadius(w * 0.12f),
                    style = Stroke(width = stroke)
                )
                // Conector tipo "caja" de plugin
                drawLine(
                    color = tint,
                    start = Offset(x + w * 0.5f, y),
                    end = Offset(x + w * 0.5f, y + h * 0.35f),
                    strokeWidth = stroke
                )
                drawCircle(
                    color = tint,
                    radius = stroke * 0.8f,
                    center = Offset(x + w * 0.5f, y + h * 0.45f)
                )
            }
            DeviceType.WIIU_APP -> {
                // GamePad de Wii U: pantalla central + botones laterales
                val w = size.width * 0.9f
                val h = size.height * 0.6f
                val x = (size.width - w) / 2
                val y = (size.height - h) / 2
                drawRoundRect(
                    color = tint,
                    topLeft = Offset(x, y),
                    size = Size(w, h),
                    cornerRadius = CornerRadius(w * 0.18f),
                    style = Stroke(width = stroke)
                )
                // Pantalla
                drawRoundRect(
                    color = tint,
                    topLeft = Offset(x + w * 0.25f, y + h * 0.15f),
                    size = Size(w * 0.5f, h * 0.4f),
                    cornerRadius = CornerRadius(w * 0.03f),
                    style = Stroke(width = stroke * 0.75f)
                )
                // Botones
                drawCircle(
                    color = tint,
                    radius = stroke * 1.1f,
                    center = Offset(x + w * 0.25f, y + h * 0.75f)
                )
                drawCircle(
                    color = tint,
                    radius = stroke * 1.1f,
                    center = Offset(x + w * 0.75f, y + h * 0.75f)
                )
            }
        }
    }
}
