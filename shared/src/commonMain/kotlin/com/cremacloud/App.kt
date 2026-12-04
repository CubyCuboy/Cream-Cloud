package com.cremacloud

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeContentPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import com.cremacloud.ui.Button
import com.cremacloud.ui.ButtonStyle
import com.cremacloud.ui.LocalButtonStyle
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.IconButton
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import com.cremacloud.ui.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.PrimaryTabRow
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import com.cremacloud.ui.TextButton
import com.cremacloud.ui.GlassSurface
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.keyframes
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.Canvas
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shadow
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.foundation.border
import com.cremacloud.ui.ConfigScreen
import com.cremacloud.ui.DrivePanel
import com.cremacloud.ui.rememberDriveConnection
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontFamily
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cremacloud.core.ConnectionNotificationInfo
import com.cremacloud.core.CremaProtocol
import com.cremacloud.core.PlatformBackHandler
import com.cremacloud.core.deleteSavedFile
import com.cremacloud.core.DeviceType
import com.cremacloud.core.GameTitle
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.ui.CoversScreen
import com.cremacloud.core.LocalServerState
import com.cremacloud.core.ReceivedTestPacket
import com.cremacloud.core.SentPacketRecord
import com.cremacloud.core.UsbBridgeState
import com.cremacloud.core.VerifiedPeer
import com.cremacloud.core.setConnectionCloseHandler
import com.cremacloud.core.updateConnectionNotification
import com.cremacloud.core.notifyAndroid
import com.cremacloud.testtransfer.OutboxFileSummary
import com.cremacloud.testtransfer.PeerTransport
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.ui.AppNotch
import com.cremacloud.ui.NotchPage
import com.cremacloud.ui.NotchConnection
import com.cremacloud.ui.NotchConnectionState
import com.cremacloud.ui.isUsbConnectionTarget
import com.cremacloud.ui.AutoTestUiState
import com.cremacloud.ui.forLan
import com.cremacloud.ui.ClientTestTransferSection
import com.cremacloud.ui.ClientUiState
import com.cremacloud.ui.CremaAppTheme
import com.cremacloud.ui.CREAM_CLOUD_VERSION
import com.cremacloud.ui.SettingsScreen
import com.cremacloud.ui.CremaCloudViewModel
import com.cremacloud.ui.DeviceGlyph
import com.cremacloud.ui.deviceAccent
import com.cremacloud.ui.ReceiveConsentChoice
import com.cremacloud.ui.Screen
import com.cremacloud.ui.ServerTestTransferSection
import com.cremacloud.ui.TransferredFileCard
import com.cremacloud.ui.UiMode
import com.cremacloud.ui.formatByteSize
import androidx.compose.material3.FloatingActionButton
import androidx.compose.ui.text.style.TextAlign
import java.util.Locale
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

private fun Modifier.aeroWallpaper(background: Color): Modifier = drawWithCache {
    val dark = background.luminance() < 0.35f
    val sky = lerp(background, Color(0xFF48DBFB), if (dark) 0.12f else 0.30f)
    val sea = lerp(background, Color(0xFF42BAD2), if (dark) 0.14f else 0.32f)
    val mint = lerp(background, Color(0xFF8ED6AC), if (dark) 0.16f else 0.45f)
    val skyGradient = Brush.verticalGradient(
        0f to sky,
        0.50f to background,
        1f to sea
    )
    val light = Brush.radialGradient(
        colors = listOf(Color.White.copy(alpha = if (dark) 0.08f else 0.66f), Color.Transparent),
        center = Offset(size.width * 0.24f, size.height * 0.13f),
        radius = size.maxDimension.coerceAtLeast(1f) * 0.55f
    )
    val horizon = Path().apply {
        moveTo(0f, size.height * 0.92f)
        cubicTo(
            size.width * 0.36f, size.height * 0.71f,
            size.width * 0.68f, size.height * 0.98f,
            size.width, size.height * 0.80f
        )
        lineTo(size.width, size.height)
        lineTo(0f, size.height)
        close()
    }
    val horizonGradient = Brush.verticalGradient(
        colors = listOf(Color.Transparent, mint),
        startY = size.height * 0.74f,
        endY = size.height
    )
    onDrawBehind {
        drawRect(skyGradient)
        drawRect(light)
        drawPath(horizon, horizonGradient)
    }
}


private enum class ThemeIconKind { SERVER, CLOUD, DRIVE, LAN, USB, SETTINGS, BACK, PLAY, STOP, CHECK, SEARCH }

@Composable
private fun ThemeIcon(
    kind: ThemeIconKind,
    modifier: Modifier,
    tint: Color
) {
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val shape = RoundedCornerShape(25)
    val accent = MaterialTheme.colorScheme.primary
    val frame = if (aero) {
        modifier.shadow(5.dp, shape, spotColor = accent)
            .clip(shape)
            .background(
                Brush.verticalGradient(
                    0f to Color.White,
                    0.46f to lerp(Color.White, accent, 0.12f),
                    0.50f to lerp(Color.White, accent, 0.30f),
                    1f to lerp(Color.White, accent, 0.52f)
                )
            )
            .border(1.dp, Color.White, shape)
            .padding(3.dp)
    } else modifier
    val glyph = if (aero) lerp(accent, Color(0xFF102932), 0.58f) else tint
    Canvas(modifier = frame) {
        val stroke = size.minDimension * 0.07f
        when (kind) {
            ThemeIconKind.PLAY -> {
                val path = androidx.compose.ui.graphics.Path().apply {
                    moveTo(size.width*.26f, size.height*.15f)
                    lineTo(size.width*.82f, size.height*.50f)
                    lineTo(size.width*.26f, size.height*.85f)
                    close()
                }
                drawPath(path,glyph)
            }
            ThemeIconKind.STOP -> drawRoundRect(glyph, Offset(size.width*.23f,size.height*.23f),
                Size(size.width*.54f,size.height*.54f), CornerRadius(size.width*.08f))
            ThemeIconKind.CHECK -> {
                drawLine(glyph,Offset(size.width*.18f,size.height*.51f),Offset(size.width*.42f,size.height*.75f),stroke*1.8f,StrokeCap.Round)
                drawLine(glyph,Offset(size.width*.42f,size.height*.75f),Offset(size.width*.83f,size.height*.26f),stroke*1.8f,StrokeCap.Round)
            }
            ThemeIconKind.SEARCH -> {
                drawCircle(glyph,size.minDimension*.24f,Offset(size.width*.42f,size.height*.41f),style=Stroke(stroke*1.4f))
                drawLine(glyph,Offset(size.width*.59f,size.height*.59f),Offset(size.width*.82f,size.height*.82f),stroke*1.5f,StrokeCap.Round)
            }
            ThemeIconKind.CLOUD -> {
                val w = size.width
                val h = size.height
                drawCircle(glyph, radius = w * 0.28f, center = Offset(w * 0.35f, h * 0.58f))
                drawCircle(glyph, radius = w * 0.22f, center = Offset(w * 0.55f, h * 0.42f))
                drawCircle(glyph, radius = w * 0.20f, center = Offset(w * 0.72f, h * 0.58f))
                drawRoundRect(
                    glyph,
                    topLeft = Offset(w * 0.22f, h * 0.52f),
                    size = Size(w * 0.62f, h * 0.28f),
                    cornerRadius = CornerRadius(w * 0.14f, h * 0.14f)
                )
            }
            ThemeIconKind.DRIVE -> {
                val w = size.width
                val h = size.height
                val rim = CornerRadius(w * 0.085f)
                drawRoundRect(
                    glyph,
                    topLeft = Offset(w * 0.22f, h * 0.44f),
                    size = Size(w * 0.56f, h * 0.30f),
                    cornerRadius = rim,
                    style = Stroke(width = stroke)
                )
                drawCircle(glyph, radius = w * 0.035f, center = Offset(w * 0.35f, h * 0.60f))
                drawLine(
                    glyph, Offset(w * 0.50f, h * 0.21f), Offset(w * 0.50f, h * 0.55f),
                    strokeWidth = stroke, cap = StrokeCap.Round
                )
                drawLine(
                    glyph, Offset(w * 0.38f, h * 0.34f), Offset(w * 0.50f, h * 0.21f),
                    strokeWidth = stroke, cap = StrokeCap.Round
                )
                drawLine(
                    glyph, Offset(w * 0.50f, h * 0.21f), Offset(w * 0.62f, h * 0.34f),
                    strokeWidth = stroke, cap = StrokeCap.Round
                )
            }
            ThemeIconKind.SERVER -> {
                val w = size.width
                val h = size.height
                val rackW = w * 0.7f
                val rackH = h * 0.32f
                val x = (w - rackW) / 2f
                val y1 = h * 0.08f
                val y2 = h * 0.60f
                val radius = CornerRadius(rackH * 0.18f, rackH * 0.18f)
                drawRoundRect(glyph, topLeft = Offset(x, y1), size = Size(rackW, rackH), cornerRadius = radius, style = Stroke(width = stroke))
                drawRoundRect(glyph, topLeft = Offset(x, y2), size = Size(rackW, rackH), cornerRadius = radius, style = Stroke(width = stroke))
                val dotR = rackH * 0.12f
                val cx1 = x + rackW * 0.25f
                val cx2 = x + rackW * 0.75f
                val cy1 = y1 + rackH / 2f
                val cy2 = y2 + rackH / 2f
                drawCircle(glyph, radius = dotR, center = Offset(cx1, cy1))
                drawCircle(glyph, radius = dotR, center = Offset(cx2, cy1))
                drawCircle(glyph, radius = dotR, center = Offset(cx1, cy2))
                drawCircle(glyph, radius = dotR, center = Offset(cx2, cy2))
            }
            ThemeIconKind.LAN -> {
                val w = size.width
                val h = size.height
                val cx = w / 2f
                val cy = h * 0.64f
                val maxR = w * 0.42f
                val startAngle = 195f
                val sweepAngle = 150f
                for (i in 0..2) {
                    val r = maxR - i * maxR * 0.27f
                    drawArc(
                        glyph,
                        startAngle = startAngle,
                        sweepAngle = sweepAngle,
                        useCenter = false,
                        topLeft = Offset(cx - r, cy - r),
                        size = Size(r * 2f, r * 2f),
                        style = Stroke(width = stroke)
                    )
                }
                drawCircle(glyph, radius = w * 0.075f, center = Offset(cx, cy))
            }
            ThemeIconKind.USB -> {
                val w = size.width
                val h = size.height
                // Trazo fino y elegante para el icono USB global
                val stroke = size.minDimension * 0.045f

                val plugW = w * 0.34f
                val plugH = h * 0.26f
                val plugX = (w - plugW) / 2f
                val plugY = h * 0.12f

                drawRoundRect(
                    glyph,
                    topLeft = Offset(plugX, plugY),
                    size = Size(plugW, plugH),
                    cornerRadius = CornerRadius(plugW * 0.10f),
                    style = Stroke(width = stroke)
                )

                val pinW = plugW * 0.18f
                val pinH = plugH * 0.34f
                val pinY = plugY + plugH * 0.28f
                drawRoundRect(
                    glyph,
                    topLeft = Offset(plugX + plugW * 0.20f, pinY),
                    size = Size(pinW, pinH),
                    cornerRadius = CornerRadius(pinW * 0.12f),
                    style = Stroke(width = stroke)
                )
                drawRoundRect(
                    glyph,
                    topLeft = Offset(plugX + plugW * 0.62f, pinY),
                    size = Size(pinW, pinH),
                    cornerRadius = CornerRadius(pinW * 0.12f),
                    style = Stroke(width = stroke)
                )

                val bodyW = w * 0.44f
                val bodyH = h * 0.32f
                val bodyX = (w - bodyW) / 2f
                val bodyY = plugY + plugH + h * 0.02f
                drawRoundRect(
                    glyph,
                    topLeft = Offset(bodyX, bodyY),
                    size = Size(bodyW, bodyH),
                    cornerRadius = CornerRadius(bodyW * 0.12f),
                    style = Stroke(width = stroke)
                )

                val cableX = w / 2f
                val cableYStart = bodyY + bodyH
                val cableYEnd = h * 0.92f
                drawLine(
                    glyph,
                    start = Offset(cableX, cableYStart),
                    end = Offset(cableX, cableYEnd),
                    strokeWidth = stroke * 1.6f,
                    cap = StrokeCap.Round
                )
            }
            ThemeIconKind.SETTINGS -> {
                val c = Offset(size.width / 2f, size.height / 2f)
                val rInner = size.minDimension * 0.14f
                val rOuter = size.minDimension * 0.30f
                val tooth = size.minDimension * 0.10f
                val count = 12
                for (i in 0 until count) {
                    val a = i * (2f * PI.toFloat() / count)
                    val dx = cos(a.toDouble()).toFloat()
                    val dy = sin(a.toDouble()).toFloat()
                    drawLine(
                        glyph,
                        start = Offset(c.x + dx * rOuter, c.y + dy * rOuter),
                        end = Offset(c.x + dx * (rOuter + tooth), c.y + dy * (rOuter + tooth)),
                        strokeWidth = stroke * 1.7f,
                        cap = StrokeCap.Round
                    )
                }
                drawCircle(glyph, radius = rInner, center = c, style = Stroke(width = stroke))
                drawCircle(glyph, radius = rOuter, center = c, style = Stroke(width = stroke))
            }
            ThemeIconKind.BACK -> {
                val strokeW = size.minDimension * 0.09f
                val y = size.height / 2f
                val xStart = size.width * 0.82f
                val xEnd = size.width * 0.18f
                val head = size.minDimension * 0.16f
                drawLine(glyph, start = Offset(xStart, y), end = Offset(xEnd, y), strokeWidth = strokeW)
                drawLine(glyph, start = Offset(xEnd, y), end = Offset(xEnd + head, y - head * 0.7f), strokeWidth = strokeW)
                drawLine(glyph, start = Offset(xEnd, y), end = Offset(xEnd + head, y + head * 0.7f), strokeWidth = strokeW)
            }
        }
    }
}

private enum class TransportKind { CABLE, LAN }

@Composable
private fun ConnectionGuideCard(kind: TransportKind) {
    var expanded by remember { mutableStateOf(false) }
    val icon: ThemeIconKind
    val title: String
    val subtitle: String
    val details: List<String>
    when (kind) {
        TransportKind.CABLE -> {
            icon = ThemeIconKind.USB
            title = "Conexión por cable USB (ADB)"
            subtitle = "Une tu celular a la PC con un cable USB y depuración activada."
            details = listOf(
                "1. Conecta el celular por USB y activa Depuración USB en Opciones de desarrollador.",
                "2. En la app de PC pulsa Detectar USB y crea el túnel correspondiente.",
                "3. En este dispositivo define la dirección 127.0.0.1:8765.",
                "4. Pulsa Iniciar prueba para verificar la conexión automáticamente."
            )
        }
        TransportKind.LAN -> {
            icon = ThemeIconKind.LAN
            title = "Conexión por servidor local (LAN)"
            subtitle = "Conecta dispositivos dentro de la misma red Wi-Fi / Ethernet."
            details = listOf(
                "1. Asegúrate de que ambos dispositivos estén en la misma red.",
                "2. En uno de ellos inicia el servidor local (botón Iniciar servidor).",
                "3. En el otro, escribe la IP del servidor (o búscala con Buscar LAN).",
                "4. Pulsa Iniciar prueba para verificar la conexión automáticamente."
            )
        }
    }
    Card(
        colors = CardDefaults.cardColors(
            containerColor = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.45f)
        ),
        modifier = Modifier
            .fillMaxWidth()
            .clickable { expanded = !expanded }
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                ThemeIcon(
                    kind = icon,
                    modifier = Modifier.size(40.dp),
                    tint = MaterialTheme.colorScheme.onSecondaryContainer
                )
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = title,
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold,
                        color = MaterialTheme.colorScheme.onSecondaryContainer
                    )
                    Text(
                        text = subtitle,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.85f)
                    )
                }
                Text(
                    text = if (expanded) "▲" else "▼",
                    style = MaterialTheme.typography.labelLarge,
                    color = MaterialTheme.colorScheme.onSecondaryContainer
                )
            }
            AnimatedVisibility(
                visible = expanded,
                enter = expandVertically() + fadeIn(),
                exit = shrinkVertically() + fadeOut()
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    HorizontalDivider()
                    details.forEach { line ->
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text("•", color = MaterialTheme.colorScheme.primary, fontWeight = FontWeight.Bold)
                            Text(
                                text = line,
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSecondaryContainer
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun AutoTestOverlay(
    state: AutoTestUiState,
    localDeviceName: String,
    localDeviceType: DeviceType,
    remoteDeviceName: String,
    remoteDeviceType: DeviceType?,
    onDismiss: () -> Unit,
    onRetry: () -> Unit
) {
    Box(modifier = Modifier.fillMaxSize()) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .background(Color.Black.copy(alpha = 0.5f))
                .clickable(enabled = !state.running) { onDismiss() }
        )
        AnimatedVisibility(
            visible = true,
            modifier = Modifier.align(Alignment.Center),
            enter = fadeIn() + scaleIn(initialScale = 0.9f),
            exit = fadeOut()
        ) {
            Card(
                shape = RoundedCornerShape(24.dp),
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
                elevation = CardDefaults.cardElevation(defaultElevation = 12.dp),
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 28.dp)
            ) {
                Column(
                    modifier = Modifier.padding(24.dp),
                    verticalArrangement = Arrangement.spacedBy(14.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            text = "Prueba automática",
                            style = MaterialTheme.typography.titleLarge,
                            fontWeight = FontWeight.Bold,
                            modifier = Modifier.weight(1f)
                        )
                        if (!state.running) {
                            TextButton(onClick = onDismiss) {
                                Text("✕", style = MaterialTheme.typography.titleMedium)
                            }
                        }
                    }

                    HorizontalDivider()

                    TwoWayHandshakeVisualizer(
                        localDeviceName = localDeviceName,
                        localDeviceType = localDeviceType,
                        remoteDeviceName = remoteDeviceName,
                        remoteDeviceType = remoteDeviceType,
                        isConnectionVerified = state.success,
                        isTesting = state.running
                    )

                    state.steps.forEachIndexed { index, label ->
                        val done = index < state.currentStep
                        val active = index == state.currentStep && state.running
                        val failed = index == state.currentStep && !state.running && !state.success && state.error != null
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(12.dp)
                        ) {
                            Box(
                                modifier = Modifier
                                    .size(22.dp)
                                    .clip(CircleShape)
                                    .background(
                                        when {
                                            done -> MaterialTheme.colorScheme.tertiaryContainer
                                            failed -> MaterialTheme.colorScheme.errorContainer
                                            active -> MaterialTheme.colorScheme.surfaceVariant
                                            else -> MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)
                                        }
                                    ),
                                contentAlignment = Alignment.Center
                            ) {
                                when {
                                    done -> Text(
                                        text = "✓",
                                        style = MaterialTheme.typography.labelMedium,
                                        fontWeight = FontWeight.Bold,
                                        color = MaterialTheme.colorScheme.onTertiaryContainer
                                    )
                                    failed -> Text(
                                        text = "✗",
                                        style = MaterialTheme.typography.labelMedium,
                                        fontWeight = FontWeight.Bold,
                                        color = MaterialTheme.colorScheme.onErrorContainer
                                    )
                                    active -> CircularProgressIndicator(
                                        modifier = Modifier.size(18.dp),
                                        strokeWidth = 2.dp
                                    )
                                    else -> Box(
                                        modifier = Modifier
                                            .size(6.dp)
                                            .clip(CircleShape)
                                            .background(MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.4f))
                                    )
                                }
                            }
                            Text(
                                text = label,
                                style = MaterialTheme.typography.bodyMedium,
                                fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal,
                                color = when {
                                    done -> MaterialTheme.colorScheme.onSurface
                                    failed -> MaterialTheme.colorScheme.error
                                    active -> MaterialTheme.colorScheme.primary
                                    else -> MaterialTheme.colorScheme.onSurfaceVariant
                                }
                            )
                        }
                    }

                    if (state.running) {
                        LinearProgressIndicator(
                            progress = { ((state.currentStep + 1).toFloat() / state.steps.size).coerceIn(0f, 1f) },
                            modifier = Modifier.fillMaxWidth().height(6.dp)
                        )
                        Text(
                            text = "Probando conexión...",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }

                    when {
                        state.running -> Unit
                        state.success -> {
                            Surface(
                                color = MaterialTheme.colorScheme.tertiaryContainer,
                                shape = RoundedCornerShape(12.dp),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Column(
                                    modifier = Modifier.padding(14.dp),
                                    verticalArrangement = Arrangement.spacedBy(4.dp)
                                ) {
                                    Text(
                                        text = "✓ Conexión verificada correctamente.",
                                        style = MaterialTheme.typography.bodyMedium,
                                        fontWeight = FontWeight.SemiBold,
                                        color = MaterialTheme.colorScheme.onTertiaryContainer
                                    )
                                    Text(
                                        text = "Ping y paquetes (64 B, 4 KB, 64 KB) completados con éxito.",
                                        style = MaterialTheme.typography.bodySmall,
                                        color = MaterialTheme.colorScheme.onTertiaryContainer.copy(alpha = 0.85f)
                                    )
                                }
                            }
                            Button(onClick = onDismiss, modifier = Modifier.fillMaxWidth()) {
                                Text("Cerrar")
                            }
                        }
                        else -> {
                            Surface(
                                color = MaterialTheme.colorScheme.errorContainer,
                                shape = RoundedCornerShape(12.dp),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Text(
                                    text = state.error ?: "La prueba falló.",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onErrorContainer,
                                    modifier = Modifier.padding(14.dp)
                                )
                            }
                            Row(
                                horizontalArrangement = Arrangement.spacedBy(10.dp),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                OutlinedButton(
                                    onClick = onRetry,
                                    modifier = Modifier.weight(1f)
                                ) {
                                    Text("Reintentar")
                                }
                                Button(onClick = onDismiss, modifier = Modifier.weight(1f)) {
                                    Text("Cerrar")
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
@Composable
fun App(launcherIconSettings: (@Composable () -> Unit)? = null) {
    val vm: CremaCloudViewModel = viewModel { CremaCloudViewModel() }
    val appearanceReady by vm.appearanceReady.collectAsState()
    if (!appearanceReady) return
    val driveConnection = rememberDriveConnection()
    val theme by vm.currentTheme.collectAsState()
    CremaAppTheme(
        theme = theme,
        buttonStyle = vm.buttonStyle.collectAsState().value
    ) {
        val serverState by vm.serverState.collectAsState()
        val receivedPackets by vm.receivedPackets.collectAsState()
        val verifiedPeers by vm.verifiedPeers.collectAsState()
        val usbState by vm.usbState.collectAsState()
        val clientState by vm.clientState.collectAsState()
        val connectionRecovery by vm.connectionRecovery.collectAsState()
        val deviceName by vm.deviceNameInput.collectAsState()
        val portInput by vm.portInput.collectAsState()
        val serverReceivedFiles by vm.serverReceivedFiles.collectAsState()
        val serverOutboxFiles by vm.serverOutboxFiles.collectAsState()
        LaunchedEffect(serverReceivedFiles, clientState.clientTransferredFiles) {
            driveConnection.ingestTransfers(serverReceivedFiles + clientState.clientTransferredFiles.filter {
                it.direction == com.cremacloud.testtransfer.TransferDirection.DOWNLOADED_FROM_SERVER
            })
        }
        val screen by vm.screen.collectAsState()
        val autoTest by vm.autoTest.collectAsState()
        val startupDestination by vm.startupDestination.collectAsState()
        val uiMode by vm.uiMode.collectAsState()
        val pendingReceive by vm.pendingReceive.collectAsState()
        val receivePolicy by vm.receivePolicy.collectAsState()
        val storageFolderLabel by vm.storageFolderLabel.collectAsState()
        val coverStatus by vm.coverStatus.collectAsState()
        val coversSystem by vm.coversSystem.collectAsState()
        val coversQuery by vm.coversQuery.collectAsState()
        val coversResults by vm.coversResults.collectAsState()
        val downloadedCovers by vm.downloadedCovers.collectAsState()
        val coverDownloads by vm.coverDownloads.collectAsState()
        val coverAlternatives by vm.coverAlternatives.collectAsState()
        val catalogLoading by vm.catalogLoading.collectAsState()
        val catalogUnavailable by vm.catalogUnavailable.collectAsState()
        var coverActivityRequest by remember { mutableIntStateOf(0) }
        var coverSelectionActive by remember { mutableStateOf(false) }
        var requestedCover by remember { mutableStateOf<GameTitle?>(null) }
        val pendingCovers = remember(coverDownloads) { coverDownloads.values.filter { it.isPending } }
        val activeCoverTitles = remember(pendingCovers, coverAlternatives) {
            (coverAlternatives.values + pendingCovers.sortedBy { it.phase.ordinal }.asReversed().map { it.title }).distinct()
        }
        val smartCoverDownload by vm.smartCoverDownload.collectAsState()
        val snackbarHostState = remember { SnackbarHostState() }
        val coroutineScope = rememberCoroutineScope()
        var wasVerified by remember { mutableStateOf(false) }
        val firstRunIsAndroid = vm.platformInfo.deviceType.isAndroid
        var showFirstRunFolderDialog by remember {
            mutableStateOf(firstRunIsAndroid && vm.storageFolderLabel.value == null)
        }
        val incomingQueue by vm.incomingFiles.collectAsState()
        LaunchedEffect(clientState.isConnectionVerified) {
            if (clientState.isConnectionVerified && !wasVerified) {
                snackbarHostState.showSnackbar("✓ Conexión exitosa — listo para pasar imágenes y archivos")
            }
            wasVerified = clientState.isConnectionVerified
        }

        val hasClientLink = clientState.canTransferFiles || clientState.isConnectionVerified
        val activePeer = verifiedPeers.firstOrNull { it.isReady }
        val hasActiveConnection = hasClientLink || activePeer != null
        val usbLink = isUsbConnectionTarget(if (hasClientLink) clientState.targetAddress else activePeer?.peerIp.orEmpty())
        val notification = if (hasActiveConnection) {
            ConnectionNotificationInfo(
                visible = true,
                transportLabel = if (usbLink) "USB (ADB)" else "LAN",
                targetAddress = if (hasClientLink) clientState.targetAddress else activePeer?.peerIp.orEmpty(),
                verified = true,
                serverLabel = if (hasClientLink) clientState.verifiedServerLabel else activePeer?.peerName,
                deviceModelLabel = vm.platformInfo.defaultDeviceName
            )
        } else null
        LaunchedEffect(notification) {
            updateConnectionNotification(notification)
        }
        LaunchedEffect(Unit) {
            setConnectionCloseHandler { vm.finalizeConnection() }
        }
        DisposableEffect(Unit) {
            onDispose { setConnectionCloseHandler(null) }
        }

        // Verificación mutua reactiva: si el otro lado ya superó su prueba y reportó el
        // resultado positivo, este lado se marca como listo automáticamente sin repetirla.
        LaunchedEffect(screen) {
            while (true) {
                delay(3000)
                vm.refreshMutualVerification()
                vm.autoRecoverConnection()
            }
        }

        // Notificación Android al recibir un archivo descargado del servidor.
        var lastDownloadedFileId by remember { mutableStateOf<String?>(null) }
        LaunchedEffect(clientState.clientTransferredFiles) {
            val newest = clientState.clientTransferredFiles.firstOrNull()
            if (newest != null && newest.id != lastDownloadedFileId && newest.direction == TransferDirection.DOWNLOADED_FROM_SERVER) {
                lastDownloadedFileId = newest.id
                notifyAndroid(
                    title = "Archivo recibido",
                    message = "${newest.filename} · descargado desde ${newest.peerDeviceName ?: "el servidor"} (${newest.transport?.labelEs ?: "local"})"
                )
            }
        }

        // Mantiene el outbox actualizado fuera de la pantalla Enviar/Recibir para
        // poder avisar de archivos pendientes aunque no estés ahí.
        LaunchedEffect(clientState.canTransferFiles, clientState.targetAddress, screen) {
            while (clientState.canTransferFiles) {
                vm.refreshServerOutbox()
                delay(if (screen == Screen.TRANSFER) 2000 else 5000)
            }
        }
        val seenPendingIds = remember { mutableStateListOf<String>() }
        LaunchedEffect(clientState.serverOutbox, screen) {
            if (screen == Screen.TRANSFER) return@LaunchedEffect
            clientState.serverOutbox.forEach { item ->
                if (item.id !in seenPendingIds) {
                    seenPendingIds.add(item.id)
                    notifyAndroid(
                        title = "Archivo pendiente",
                        message = "${item.filename} · pendiente por aceptar (${formatSizeForDialog(item.sizeBytes)}). Toca para abrir Enviar/Recibir."
                    )
                }
            }
        }

        val lanScreen = screen == Screen.LOCAL_LAN
        val visibleClient = if (lanScreen) clientState.forLan() else clientState
        val visiblePeer = if (lanScreen) verifiedPeers.firstOrNull { it.isReady && !isUsbConnectionTarget(it.peerIp) } else activePeer
        val visibleClientLink = visibleClient.canTransferFiles || visibleClient.isConnectionVerified
        val visibleLink = visibleClientLink || visiblePeer != null
        val recovery = connectionRecovery?.takeUnless { visibleLink || (lanScreen && isUsbConnectionTarget(it.target)) }
        val driveAccount = driveConnection.account
        val usbRoute = when {
            lanScreen -> false
            visibleLink -> usbLink
            recovery != null -> isUsbConnectionTarget(recovery.target)
            screen == Screen.LOCAL_USB -> true
            else -> false
        }
        val connection = when {
            visibleLink -> {
                val transport = if (usbRoute) "USB" else "LAN"
                val target = if (visibleClientLink) visibleClient.targetAddress else visiblePeer?.peerIp.orEmpty()
                val name = if (visibleClientLink) visibleClient.verifiedServerLabel
                    else visiblePeer?.let { it.peerDeviceType.displayName(it.peerName) }
                NotchConnection(
                    title = name?.takeIf { it.isNotBlank() } ?: "Dispositivo conectado",
                    detail = "$transport · $target",
                    state = NotchConnectionState.CONNECTED
                )
            }
            recovery != null -> NotchConnection(
                title = if (recovery.retrying) "Reconectando…" else "Conexión interrumpida",
                detail = listOfNotNull(if (usbRoute) "USB" else "LAN", recovery.peerName, recovery.target)
                    .distinct().joinToString(" · "),
                state = NotchConnectionState.LOST
            )
            serverState.isRunning -> NotchConnection(
                "Servidor local disponible",
                "${if (usbRoute) "USB" else "LAN"} · Puerto ${serverState.port}",
                NotchConnectionState.WAITING
            )
            driveAccount != null && screen in setOf(Screen.CLOUD, Screen.GOOGLE_DRIVE) -> NotchConnection(
                "Google Drive",
                driveAccount.email,
                NotchConnectionState.CLOUD
            )
            screen == Screen.LOCAL_USB || screen == Screen.LOCAL_LAN -> NotchConnection(
                "${if (usbRoute) "USB" else "LAN"} · Sin conexión",
                visibleClient.targetAddress,
                NotchConnectionState.WAITING
            )
            else -> NotchConnection("Sin conexión local", "USB o LAN", NotchConnectionState.IDLE)
        }

        val canFinishConnection = hasActiveConnection || serverState.isRunning
        var showEndConnectionDialog by remember { mutableStateOf(false) }
        var shaking by remember { mutableStateOf(false) }
        val shake = remember { Animatable(0f) }
        LaunchedEffect(canFinishConnection) {
            if (!canFinishConnection) showEndConnectionDialog = false
        }
        val requestEndConnection: () -> Unit = {
            if (!shaking && !showEndConnectionDialog) {
                shaking = true
                coroutineScope.launch {
                    try {
                        shake.animateTo(0f, keyframes {
                            durationMillis = 320
                            0f at 0
                            (-8f) at 50
                            7f at 105
                            (-5f) at 160
                            4f at 215
                            (-2f) at 270
                            0f at 320
                        })
                        showEndConnectionDialog = true
                    } finally {
                        shaking = false
                    }
                }
            }
        }

        Box(modifier = Modifier.fillMaxSize()) {
            PlatformBackHandler(
                enabled = screen != Screen.MODE_SELECT || pendingReceive != null || incomingQueue.isNotEmpty(),
                onBack = {
                    if (pendingReceive != null) {
                        vm.resolveReceive(ReceiveConsentChoice.DENY)
                    } else {
                        vm.dismissAllIncoming()
                        vm.goBack()
                    }
                }
            )
            val palette = MaterialTheme.colorScheme
            val wallpaper = if (LocalButtonStyle.current == ButtonStyle.FRUTIGER) {
                Modifier.aeroWallpaper(palette.background)
            } else Modifier
            Surface(
                modifier = Modifier.fillMaxSize().graphicsLayer { translationX = shake.value.dp.toPx() },
                color = palette.background
            ) {
                Column(
                    modifier = Modifier
                        .fillMaxSize()
                        .then(wallpaper)
                        .safeContentPadding()
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    AnimatedVisibility(
                        visible = screen != Screen.COVERS || !coverSelectionActive,
                        enter = expandVertically(expandFrom = Alignment.Top) + fadeIn(),
                        exit = shrinkVertically(shrinkTowards = Alignment.Top) + fadeOut()
                    ) {
                        AppNotch(
                            page = screen.notchPage(),
                            backButton = if (screen == Screen.MODE_SELECT) null else {
                                {
                                    BackButton {
                                        vm.dismissAllIncoming()
                                        vm.goBack()
                                    }
                                }
                            },
                            connection = connection,
                            localDownload = clientState.downloadingFilename,
                            driveDownload = driveConnection.downloadingFilename,
                            coverDownloadCount = pendingCovers.size + coverAlternatives.size,
                            activeCoverTitles = activeCoverTitles,
                            pendingLocalFiles = clientState.serverOutbox.size,
                            retrying = recovery?.retrying == true,
                            onOpenConnection = {
                                when (connection.state) {
                                    NotchConnectionState.IDLE -> vm.selectLocal()
                                    NotchConnectionState.CLOUD -> vm.selectGoogleDrive()
                                    else -> vm.openConnectionScreen(usbRoute)
                                }
                            },
                            onResumeConnection = if (recovery == null) null else vm::resumeConnection,
                            onFinishConnection = if (canFinishConnection) requestEndConnection else null,
                            onOpenFiles = vm::openTransfer,
                            onOpenDrive = vm::selectGoogleDrive,
                            onOpenCovers = {
                                requestedCover = null
                                coverActivityRequest++
                                vm.openCovers(query = "")
                            },
                            onOpenCover = { title ->
                                requestedCover = title
                                coverActivityRequest++
                                vm.openCovers(system = title.system, query = title.titleId)
                            }
                        )
                    }

                    AnimatedContent(
                        targetState = screen,
                        transitionSpec = {
                            if (targetState.ordinal > initialState.ordinal) {
                                (slideInHorizontally { width -> width / 3 } + fadeIn(tween(220))) togetherWith
                                (slideOutHorizontally { width -> -width / 3 } + fadeOut(tween(180)))
                            } else {
                                (slideInHorizontally { width -> -width / 3 } + fadeIn(tween(220))) togetherWith
                                (slideOutHorizontally { width -> width / 3 } + fadeOut(tween(180)))
                            }
                        },
                        label = "screenTransition",
                        modifier = Modifier.fillMaxSize()
                    ) { currentScreen ->
                        when (currentScreen) {
                            Screen.SETTINGS -> SettingsScreen(viewModel = vm, launcherIconSettings = launcherIconSettings)

                            Screen.MODE_SELECT -> LinkModeMenu(
                                onLocal = vm::selectLocal,
                                onCloud = vm::selectCloud
                            )

                            Screen.CONFIG -> ConfigScreen(
                                currentName = deviceName,
                                startupDestination = startupDestination,
                                uiMode = uiMode,
                                onUiModeChange = vm::setUiMode,
                                receiveAlways = receivePolicy.alwaysAccept,
                                onReceiveAlwaysChange = vm::setReceiveAlwaysAccept,
                                onClearTransferHistory = vm::clearTransferHistory,
                                onRescanSharedFolder = vm::rescanSharedFolder,
                                onOpenSavesFolder = vm::openSavesFolder,
                                storageFolderLabel = storageFolderLabel,
                                onPickStorageFolder = vm::pickStorageFolder,
                                onOpenCovers = { vm.openCovers() },
                                smartDownload = smartCoverDownload,
                                onSmartDownloadChange = vm::setSmartCoverDownload,
                                onOpenThemeSettings = vm::openSettings,
                                onStartupDestinationChange = vm::setStartupDestination,
                                onSave = vm::updateDeviceName,
                                driveConnection = driveConnection,
                                onOpenDrive = vm::selectGoogleDrive,
                                onNotify = { msg -> coroutineScope.launch { snackbarHostState.showSnackbar(msg) } }
                            )

                            Screen.CLOUD -> CloudMenu(onDrive = vm::selectGoogleDrive, onBack = vm::goBack)

                            Screen.GOOGLE_DRIVE -> Column(
                                modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()),
                                verticalArrangement = Arrangement.spacedBy(16.dp)
                            ) {
                                DrivePanel(driveConnection, deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                    send = if (clientState.canTransferFiles || (serverState.isRunning && verifiedPeers.any { it.isReady })) vm::sendReceivedBackup else null)
                            }

                            Screen.COVERS -> CoversScreen(
                                query = coversQuery,
                                system = coversSystem,
                                results = coversResults,
                                catalogLoading = catalogLoading,
                                catalogUnavailable = catalogUnavailable,
                                onRetryCatalog = vm::refreshCoverCatalog,
                                onCheckCatalogConnection = vm::checkCoverCatalogConnection,
                                activityRequest = coverActivityRequest,
                                requestedCover = requestedCover,
                                onSelectionModeChange = { coverSelectionActive = it },
                                onConsumeActivityRequest = {
                                    coverActivityRequest = 0
                                    requestedCover = null
                                },
                                downloaded = downloadedCovers,
                                downloads = coverDownloads,
                                status = coverStatus,
                                onQueryChange = vm::updateCoversQuery,
                                onSystemChange = vm::setCoversSystem,
                                onDownloadTitle = vm::downloadCover,
                                onDownloadVariants = vm::downloadCoverVariants,
                                onDownloadAlternative = vm::downloadCoverAlternative,
                                onDownloadMultiple = vm::downloadMultipleCovers,
                                onDeleteCover = vm::deleteCover,
                                onDeleteCovers = vm::deleteCovers,
                                onDeleteAll = vm::deleteAllCoversFor,
                                onChangeActiveCover = vm::changeActiveCover
                            )

                            Screen.LOCAL_TRANSPORT -> LocalTransportMenu(
                                onUsb = vm::selectUsb,
                                onLan = vm::selectLan,
                                onTransfer = vm::openTransfer,
                                usbConnected = clientState.isConnectionVerified && clientState.targetAddress.startsWith("127.0.0.1"),
                                lanConnected = clientState.isConnectionVerified && !clientState.targetAddress.startsWith("127.0.0.1")
                            )

                            Screen.LOCAL_USB -> UsbCableScreen(
                                modifier = Modifier.fillMaxSize(),
                                usbState = usbState,
                                clientState = clientState,
                                verifiedPeers = verifiedPeers,
                                onReconnectUsb = vm::reconnectUsb,
                                onSetupAndroidToPc = vm::setupUsbAndroidToPc,
                                onSetupPcToAndroid = vm::setupUsbPcToAndroid,
                                onClearTunnels = vm::clearUsbTunnels,
                                onTargetChange = vm::updateTargetAddress,
                                onMessageChange = vm::updatePacketMessage,
                                onSizeSelect = vm::selectPayloadSize,
                                onPing = vm::pingTarget,
                                onSendPacket = vm::sendTestPacket,
                                onRunAutoTest = vm::runAutoTest,
                                onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                onRefreshOutbox = vm::refreshServerOutbox,
                                onDownloadOutbox = vm::requestDownload,
                                onOpenTransfer = vm::openTransfer,
                                localDeviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                localDeviceType = vm.platformInfo.deviceType,
                                advancedMode = uiMode == UiMode.ADVANCED
                            )

                            Screen.LOCAL_LAN -> ServerClientWorkbench(
                                modifier = Modifier.fillMaxSize(),
                                serverState = serverState,
                                deviceName = deviceName,
                                portInput = portInput,
                                clientState = clientState.forLan(),
                                autoTest = autoTest.takeUnless { isUsbConnectionTarget(clientState.targetAddress) } ?: AutoTestUiState(),
                                receivedPackets = receivedPackets,
                                verifiedPeers = verifiedPeers.filterNot { isUsbConnectionTarget(it.peerIp) },
                                onDeviceNameChange = vm::updateDeviceName,
                                onPortChange = vm::updatePortInput,
                                onToggleServer = vm::toggleServer,
                                onRefreshIps = vm::refreshLocalIps,
                                onClearPackets = vm::clearReceivedPackets,
                                onTargetChange = vm::updateTargetAddress,
                                onMessageChange = vm::updatePacketMessage,
                                onSizeSelect = vm::selectPayloadSize,
                                onDiscover = { vm.discoverLanServers() },
                                onSelectDiscovered = { vm.acceptDiscoveredServer(it) },
                                onPing = vm::pingTarget,
                                onSendPacket = vm::sendTestPacket,
                                onRunAutoTest = vm::runAutoTest,
                                onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                onRefreshOutbox = vm::refreshServerOutbox,
                                onDownloadOutbox = vm::requestDownload,
                                onOpenTransfer = vm::openTransfer,
                                localDeviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                                localDeviceType = vm.platformInfo.deviceType,
                                advancedMode = uiMode == UiMode.ADVANCED
                            )
                            Screen.TRANSFER -> TransferScreen(
                                modifier = Modifier.fillMaxSize(),
                                clientState = clientState,
                                serverReceivedFiles = serverReceivedFiles,
                                serverOutboxFiles = serverOutboxFiles,
                                serverRunning = serverState.isRunning,
                                hostPeer = verifiedPeers.firstOrNull { it.isReady },
                                localDeviceType = vm.platformInfo.deviceType,
                                onShareFileForClients = vm::pickAndStageServerFile,
                                onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                onRefreshOutbox = vm::refreshServerOutbox,
                                onDownloadOutbox = vm::requestDownload,
                                onRemoveFromHistory = vm::removeFromHistory,
                                onDeleteFile = vm::deleteFileAndRemove,
                                advancedMode = uiMode == UiMode.ADVANCED
                            )
                        }
                    }
                }
            }

            if (screen == Screen.MODE_SELECT) {
                FloatingActionButton(
                    onClick = vm::openConfig,
                    modifier = Modifier
                        .align(Alignment.BottomEnd)
                        .navigationBarsPadding()
                        .padding(16.dp)
                ) {
                    ThemeIcon(
                        kind = ThemeIconKind.SETTINGS,
                        modifier = Modifier.size(24.dp),
                        tint = MaterialTheme.colorScheme.onPrimaryContainer
                    )
                }
            }

            if (autoTest.visible && (screen == Screen.LOCAL_USB ||
                    (lanScreen && !isUsbConnectionTarget(clientState.targetAddress)))) {
                val discoveredTarget = visibleClient.discoveredServers.firstOrNull {
                    "${it.host}:${it.port}" == visibleClient.targetAddress
                }
                AutoTestOverlay(
                    state = autoTest,
                    localDeviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                    localDeviceType = vm.platformInfo.deviceType,
                    remoteDeviceName = visibleClient.verifiedServerLabel
                        ?: discoveredTarget?.let { it.deviceType.displayName(it.deviceName) }
                        ?: visiblePeer?.let { it.peerDeviceType.displayName(it.peerName) }
                        ?: if (screen == Screen.LOCAL_USB) "PC / Celular" else "Dispositivo remoto",
                    remoteDeviceType = visibleClient.remoteDeviceType ?: discoveredTarget?.deviceType ?: visiblePeer?.peerDeviceType,
                    onDismiss = vm::dismissAutoTest,
                    onRetry = { vm.runAutoTest() }
                )
            }

            val pendingItem = pendingReceive
            if (pendingItem != null) {
                IncomingFileConsentDialog(
                    item = pendingItem,
                    onAcceptAlways = { vm.resolveReceive(ReceiveConsentChoice.ACCEPT_ALWAYS) },
                    onAcceptSession = { vm.resolveReceive(ReceiveConsentChoice.ACCEPT_ALWAYS_SESSION) },
                    onAcceptOnce = { vm.resolveReceive(ReceiveConsentChoice.ACCEPT_ONCE) },
                    onDeny = { vm.resolveReceive(ReceiveConsentChoice.DENY) }
                )
            }

            val currentIncoming = if (pendingItem == null) incomingQueue.firstOrNull() else null
            if (currentIncoming != null) {
                ArrivedFileDialog(
                    item = currentIncoming,
                    onAcceptOne = { vm.dismissIncoming(currentIncoming.id) },
                    onAcceptAll = vm::dismissAllIncoming,
                    onReject = { vm.dismissIncoming(currentIncoming.id, reject = true) }
                )
            }

            if (showFirstRunFolderDialog) {
                AlertDialog(
                    onDismissRequest = { showFirstRunFolderDialog = false },
                    title = { Text("¿Dónde guardar tus archivos?") },
                    text = { Text("Elige una carpeta en tu dispositivo para recibir los archivos transmitidos. Podrás cambiarla después en Configuración.") },
                    confirmButton = {
                        TextButton(
                            onClick = {
                                showFirstRunFolderDialog = false
                                vm.pickStorageFolder()
                            }
                        ) { Text("Elegir carpeta") }
                    },
                    dismissButton = {
                        TextButton(onClick = { showFirstRunFolderDialog = false }) { Text("Ahora no") }
                    }
                )
            }

            SnackbarHost(
                hostState = snackbarHostState,
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .navigationBarsPadding()
            )

            if (showEndConnectionDialog && canFinishConnection) {
                AlertDialog(
                    onDismissRequest = { showEndConnectionDialog = false },
                    title = { Text("Finalizar conexión") },
                    text = {
                        Text("Se cerrará la conexión actual, incluido el servidor local si está activo. Luego podrás conectarte por otro medio o a otro dispositivo.")
                    },
                    confirmButton = {
                        TextButton(onClick = {
                            showEndConnectionDialog = false
                            vm.finalizeConnection()
                        }) {
                            Text("Finalizar", color = MaterialTheme.colorScheme.error)
                        }
                    },
                    dismissButton = {
                        TextButton(onClick = { showEndConnectionDialog = false }) {
                            Text("Cancelar")
                        }
                    }
                )
            }
        }
    }
}

@Composable
private fun FileConsentDialog(
    badgeIcon: ThemeIconKind,
    title: String,
    subtitle: String,
    filename: String,
    meta: String,
    onDismissRequest: () -> Unit,
    actions: @Composable ColumnScope.() -> Unit
) {
    AlertDialog(
        onDismissRequest = onDismissRequest,
        shape = RoundedCornerShape(26.dp),
        containerColor = MaterialTheme.colorScheme.surface,
        title = {
            Surface(
                color = MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.65f),
                shape = RoundedCornerShape(16.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(
                    modifier = Modifier.padding(14.dp),
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Box(
                        contentAlignment = Alignment.Center,
                        modifier = Modifier
                            .size(46.dp)
                            .clip(RoundedCornerShape(12.dp))
                            .background(MaterialTheme.colorScheme.primary)
                    ) {
                        ThemeIcon(
                            kind = badgeIcon,
                            modifier = Modifier.size(24.dp),
                            tint = MaterialTheme.colorScheme.onPrimary
                        )
                    }
                    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                        Text(
                            text = title,
                            style = MaterialTheme.typography.titleMedium,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = subtitle,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }
        },
        text = {
            Column(
                verticalArrangement = Arrangement.spacedBy(14.dp)
            ) {
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f),
                    shape = RoundedCornerShape(14.dp),
                    border = androidx.compose.foundation.BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(
                        modifier = Modifier.padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        Text(
                            text = "Archivo",
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Text(
                            text = filename,
                            style = MaterialTheme.typography.bodyLarge,
                            fontWeight = FontWeight.Bold,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis
                        )
                        Text(
                            text = meta,
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.primary
                        )
                    }
                }

                HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant)

                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    actions()
                }
            }
        },
        confirmButton = {},
        dismissButton = {}
    )
}

@Composable
private fun ConsentActionButton(
    label: String,
    onClick: () -> Unit,
    danger: Boolean = false,
    filled: Boolean = false
) {
    val container = when {
        filled && !danger -> MaterialTheme.colorScheme.primary
        danger -> MaterialTheme.colorScheme.errorContainer
        else -> MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.6f)
    }
    val content = when {
        filled && !danger -> MaterialTheme.colorScheme.onPrimary
        danger -> MaterialTheme.colorScheme.onErrorContainer
        else -> MaterialTheme.colorScheme.onSurface
    }
    Surface(
        onClick = onClick,
        color = container,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelLarge,
            fontWeight = FontWeight.SemiBold,
            color = content,
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp)
        )
    }
}

@Composable
private fun IncomingFileConsentDialog(
    item: OutboxFileSummary,
    onAcceptAlways: () -> Unit,
    onAcceptSession: () -> Unit,
    onAcceptOnce: () -> Unit,
    onDeny: () -> Unit
) {
    FileConsentDialog(
        badgeIcon = ThemeIconKind.SERVER,
        title = "Solicitud de archivo",
        subtitle = "El otro dispositivo quiere enviarte este archivo",
        filename = item.filename,
        meta = "Pendiente por aceptar · ${formatSizeForDialog(item.sizeBytes)}",
        onDismissRequest = onDeny
    ) {
        ConsentActionButton("Aceptar esta vez", onAcceptOnce, filled = true)
        ConsentActionButton("Aceptar siempre en esta sesión", onAcceptSession)
        ConsentActionButton("Aceptar siempre", onAcceptAlways)
        ConsentActionButton("Denegar", onDeny, danger = true)
    }
}

@Composable
private fun ArrivedFileDialog(
    item: TransferredFileRecord,
    onAcceptOne: () -> Unit,
    onAcceptAll: () -> Unit,
    onReject: () -> Unit
) {
    FileConsentDialog(
        badgeIcon = if (item.transport == PeerTransport.USB) ThemeIconKind.USB else ThemeIconKind.SERVER,
        title = "Archivo entrante",
        subtitle = "Recibido de ${item.peerDeviceName ?: "otro dispositivo"}",
        filename = item.filename,
        meta = "${item.transport?.labelEs ?: "Conexión local"} · ${formatSizeForDialog(item.sizeBytes)}",
        onDismissRequest = onReject
    ) {
        ConsentActionButton("Aceptar este", onAcceptOne, filled = true)
        ConsentActionButton("Aceptar todos", onAcceptAll)
        ConsentActionButton("Rechazar", onReject, danger = true)
    }
}

private fun formatSizeForDialog(bytes: Int): String {
    return when {
        bytes < 1024 -> "$bytes B"
        bytes < 1024 * 1024 -> "${bytes / 1024} KB"
        bytes < 1024L * 1024L * 1024L -> "${String.format(Locale.ROOT, "%.1f", bytes / (1024f * 1024f))} MB"
        else -> "${String.format(Locale.ROOT, "%.2f", bytes / (1024f * 1024f * 1024f))} GB"
    }
}

@Composable
private fun LinkModeMenu(
    onLocal: () -> Unit,
    onCloud: () -> Unit
) {
    Column(
        modifier = Modifier.fillMaxSize(),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Text(
            text = "Vincular dispositivos",
            style = MaterialTheme.typography.headlineSmall,
            fontWeight = FontWeight.Bold
        )
        Text(
            text = "Cream Cloud · $CREAM_CLOUD_VERSION",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
        Spacer(Modifier.height(4.dp))
        HeroModeCard(
            icon = ThemeIconKind.LAN,
            secondaryIcon = ThemeIconKind.USB,
            title = "Local",
            subtitle = "Conecta entre dispositivos sin internet: por cable USB o dentro de tu red local (LAN).",
            onClick = onLocal,
            modifier = Modifier.fillMaxWidth().weight(1f)
        )
        HeroModeCard(
            icon = ThemeIconKind.CLOUD,
            title = "Nube",
            subtitle = "Guarda y recupera respaldos ZIP con Google Drive.",
            onClick = onCloud,
            modifier = Modifier.fillMaxWidth().weight(1f)
        )
    }
}

@Composable
private fun HeroModeCard(
    icon: ThemeIconKind,
    secondaryIcon: ThemeIconKind? = null,
    title: String,
    subtitle: String,
    onClick: (() -> Unit)?,
    isPlaceholder: Boolean = false,
    checked: Boolean = false,
    modifier: Modifier = Modifier
) {
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val accent = MaterialTheme.colorScheme.primary
    val contentColor = when {
        aero -> lerp(accent, Color(0xFF10242D), 0.82f)
        isPlaceholder -> MaterialTheme.colorScheme.onSurfaceVariant
        else -> MaterialTheme.colorScheme.onPrimaryContainer
    }
    val shape = RoundedCornerShape(24.dp)
    val action = if (onClick != null) Modifier.clickable(role = Role.Button, onClick = onClick) else Modifier
    Box(modifier = modifier) {
        val frame = Modifier.fillMaxSize()
        val tile: @Composable () -> Unit = {
            Column(
                modifier = Modifier.fillMaxSize().padding(horizontal = 18.dp, vertical = 10.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center
            ) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(16.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    ThemeIcon(
                        kind = icon,
                        modifier = Modifier.size(if (aero) 54.dp else 72.dp),
                        tint = contentColor
                    )
                    if (secondaryIcon != null) {
                        ThemeIcon(
                            kind = secondaryIcon,
                            modifier = Modifier.size(if (aero) 54.dp else 72.dp),
                            tint = contentColor
                        )
                    }
                }
                Spacer(Modifier.height(10.dp))
                Text(
                    text = title,
                    style = MaterialTheme.typography.headlineSmall.copy(
                        shadow = if (aero) Shadow(Color.White, Offset(0f, 2f), 3f) else null
                    ),
                    fontWeight = FontWeight.Bold,
                    color = contentColor,
                    textAlign = TextAlign.Center
                )
                Spacer(Modifier.height(8.dp))
                Text(
                    text = subtitle,
                    style = MaterialTheme.typography.bodyMedium,
                    color = contentColor.copy(alpha = 0.85f),
                    textAlign = TextAlign.Center
                )
                if (isPlaceholder) {
                    Spacer(Modifier.height(12.dp))
                    Surface(
                        color = MaterialTheme.colorScheme.tertiaryContainer,
                        shape = RoundedCornerShape(50)
                    ) {
                        Text(
                            text = "Próximamente",
                            style = MaterialTheme.typography.labelMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = MaterialTheme.colorScheme.onTertiaryContainer,
                            modifier = Modifier.padding(horizontal = 14.dp, vertical = 6.dp)
                        )
                    }
                }
            }
        }
        if (aero) {
            val rim = if (isPlaceholder) Color(0xFF859AA5) else accent
            Box(
                frame
                    .shadow(12.dp, shape, ambientColor = rim, spotColor = rim)
                    .clip(shape)
                    .background(
                        Brush.verticalGradient(
                            0f to lerp(rim, Color.White, 0.70f),
                            0.55f to rim,
                            1f to lerp(rim, Color.Black, 0.15f)
                        )
                    )
                    .border(1.dp, lerp(rim, Color.White, 0.60f), shape)
                    .then(action)
                    .padding(5.dp)
            ) {
                GlassSurface(
                    modifier = frame,
                    shape = RoundedCornerShape(20.dp),
                    containerColor = lerp(rim, Color.White, 0.56f),
                    borderColor = Color.White.copy(alpha = 0.86f),
                    elevation = 2.dp
                ) { tile() }
            }
        } else {
            Card(
                colors = CardDefaults.cardColors(
                    containerColor = if (isPlaceholder) MaterialTheme.colorScheme.surfaceVariant
                    else MaterialTheme.colorScheme.primaryContainer
                ),
                shape = shape,
                modifier = frame.then(action)
            ) { tile() }
        }

        if (checked) {
            Surface(
                color = MaterialTheme.colorScheme.tertiary,
                shape = CircleShape,
                modifier = Modifier
                    .align(Alignment.TopEnd)
                    .padding(12.dp)
                    .size(28.dp)
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Text(
                        text = "✓",
                        style = MaterialTheme.typography.labelMedium,
                        fontWeight = FontWeight.Bold,
                        color = MaterialTheme.colorScheme.onTertiary
                    )
                }
            }
        }
    }
}

@Composable
private fun LocalTransportMenu(
    onUsb: () -> Unit,
    onLan: () -> Unit,
    onTransfer: () -> Unit,
    usbConnected: Boolean = false,
    lanConnected: Boolean = false
) {
    Column(
        modifier = Modifier.fillMaxSize(),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Text(
            text = "Vinculación local",
            style = MaterialTheme.typography.headlineSmall,
            fontWeight = FontWeight.Bold
        )
        Text(
            text = "Elige cómo quieres conectar los dispositivos localmente.",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
        Spacer(Modifier.height(4.dp))
        HeroModeCard(
            icon = ThemeIconKind.USB,
            title = "Por cable (USB)",
            subtitle = "Conecta el celular a la PC por cable USB (ADB). Ideal sin router ni internet.",
            onClick = onUsb,
            checked = usbConnected,
            modifier = Modifier.fillMaxWidth().weight(1f)
        )
        HeroModeCard(
            icon = ThemeIconKind.LAN,
            title = "Servidor local (LAN)",
            subtitle = "Conecta dispositivos dentro de la misma red Wi-Fi / Ethernet.",
            onClick = onLan,
            checked = lanConnected,
            modifier = Modifier.fillMaxWidth().weight(1f)
        )
        Surface(
            onClick = onTransfer,
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = if (LocalButtonStyle.current == ButtonStyle.FRUTIGER) 0.85f else 0.6f),
            modifier = Modifier.fillMaxWidth()
        ) {
            Row(
                modifier = Modifier.padding(16.dp),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                ShareGlyph(
                    modifier = Modifier.size(30.dp),
                    tint = MaterialTheme.colorScheme.onSecondaryContainer
                )
                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    Text(
                        text = "Enviar y recibir",
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold,
                        color = MaterialTheme.colorScheme.onSecondaryContainer
                    )
                    Text(
                        text = "Pantalla compartida para enviar y recibir imágenes/archivos entre dispositivos.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSecondaryContainer.copy(alpha = 0.85f)
                    )
                }
            }
        }
    }
}

@Composable
private fun CloudMenu(onDrive: () -> Unit, onBack: () -> Unit) {
    Column(
        modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        Text(
            text = "Nube",
            style = MaterialTheme.typography.headlineSmall,
            fontWeight = FontWeight.Bold
        )
        HeroModeCard(
            icon = ThemeIconKind.DRIVE,
            title = "Google Drive",
            subtitle = "Sube y descarga tus respaldos ZIP.",
            onClick = onDrive,
            modifier = Modifier.fillMaxWidth().height(175.dp)
        )
        HeroModeCard(
            icon = ThemeIconKind.SERVER,
            title = "WebDAV",
            subtitle = "Nextcloud y servidores NAS.",
            onClick = null,
            isPlaceholder = true,
            modifier = Modifier.fillMaxWidth().height(200.dp)
        )
        HeroModeCard(
            icon = ThemeIconKind.SERVER,
            title = "FTP / FTPS",
            subtitle = "Servidores de archivos.",
            onClick = null,
            isPlaceholder = true,
            modifier = Modifier.fillMaxWidth().height(200.dp)
        )
        OutlinedButton(onClick = onBack) { Text("Volver") }
    }
}

@Composable
private fun TwoWayHandshakeVisualizer(
    localDeviceName: String,
    localDeviceType: DeviceType,
    remoteDeviceName: String,
    remoteDeviceType: DeviceType? = null,
    isConnectionVerified: Boolean = false,
    isTesting: Boolean = false,
    modifier: Modifier = Modifier
) {
    val actualRemoteType = remoteDeviceType ?: when (localDeviceType) {
        DeviceType.WINDOWS_CEMU -> DeviceType.ANDROID_CEMU
        else -> DeviceType.WINDOWS_CEMU
    }

    val displayRemote = remoteDeviceName.ifBlank { "Dispositivo remoto" }

    val infiniteTransition = rememberInfiniteTransition(label = "handshake")

    val outgoingProgress by infiniteTransition.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(
            animation = tween(1200, easing = androidx.compose.animation.core.LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "outgoingProgress"
    )

    val responseProgress by infiniteTransition.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(
            animation = tween(1200, easing = androidx.compose.animation.core.LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "responseProgress"
    )

    Surface(
        color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f),
        shape = RoundedCornerShape(16.dp),
        border = androidx.compose.foundation.BorderStroke(
            1.dp,
            if (isConnectionVerified) MaterialTheme.colorScheme.tertiary.copy(alpha = 0.4f) else MaterialTheme.colorScheme.outlineVariant
        ),
        modifier = modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                // Dispositivo local (este dispositivo) siempre a la izquierda
                DeviceEndpointColumn(
                    deviceName = localDeviceName,
                    deviceType = localDeviceType,
                    badge = "Este dispositivo",
                    badgeEmphasized = true
                )

                Box(
                    modifier = Modifier
                        .weight(1f)
                        .height(44.dp)
                        .padding(horizontal = 10.dp),
                    contentAlignment = Alignment.Center
                ) {
                    Canvas(modifier = Modifier.fillMaxSize()) {
                        val centerY = size.height / 2f
                        val strokeWidth = 3.dp.toPx()

                        drawLine(
                            color = if (isConnectionVerified) Color(0xFF3E7C5B) else Color(0xFF8C7A68).copy(alpha = 0.5f),
                            start = Offset(0f, centerY),
                            end = Offset(size.width, centerY),
                            strokeWidth = strokeWidth,
                            cap = StrokeCap.Round
                        )

                        if (isTesting || isConnectionVerified) {
                            // Paquete de salida: local (izquierda) -> destino (derecha)
                            val outX = size.width * outgoingProgress
                            drawCircle(
                                color = Color(0xFF4E2A12),
                                radius = 5.dp.toPx(),
                                center = Offset(outX, centerY - 6.dp.toPx())
                            )
                            drawCircle(
                                color = Color(0xFFEBC9A6),
                                radius = 2.5f.dp.toPx(),
                                center = Offset(outX, centerY - 6.dp.toPx())
                            )

                            // Respuesta: destino (derecha) -> local (izquierda)
                            val inX = size.width * (1f - responseProgress)
                            drawCircle(
                                color = Color(0xFF3E7C5B),
                                radius = 5.dp.toPx(),
                                center = Offset(inX, centerY + 6.dp.toPx())
                            )
                            drawCircle(
                                color = Color(0xFF97D9B5),
                                radius = 2.5f.dp.toPx(),
                                center = Offset(inX, centerY + 6.dp.toPx())
                            )
                        }
                    }
                }

                // Dispositivo remoto (destino) a la derecha
                DeviceEndpointColumn(
                    deviceName = displayRemote,
                    deviceType = actualRemoteType,
                    badge = "Destino",
                    badgeEmphasized = false
                )
            }

            Surface(
                color = if (isConnectionVerified) {
                    MaterialTheme.colorScheme.tertiaryContainer.copy(alpha = 0.6f)
                } else if (isTesting) {
                    MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.6f)
                } else {
                    MaterialTheme.colorScheme.surface.copy(alpha = 0.6f)
                },
                shape = RoundedCornerShape(20),
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(
                    modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp),
                    horizontalArrangement = Arrangement.Center,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = when {
                            isConnectionVerified -> "✓ Enlace bidireccional verificado: $localDeviceName ⇄ $displayRemote"
                            isTesting -> "🔄 1. $localDeviceName envía → 2. $displayRemote verifica y responde..."
                            else -> "Prueba de enlace bidireccional lista"
                        },
                        style = MaterialTheme.typography.labelSmall,
                        fontWeight = FontWeight.Bold,
                        color = if (isConnectionVerified) {
                            MaterialTheme.colorScheme.onTertiaryContainer
                        } else {
                            MaterialTheme.colorScheme.onPrimaryContainer
                        }
                    )
                }
            }
        }
    }
}

@Composable
private fun DeviceEndpointColumn(
    deviceName: String,
    deviceType: DeviceType,
    badge: String,
    badgeEmphasized: Boolean
) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        DeviceGlyph(
            deviceType = deviceType,
            modifier = Modifier.size(34.dp),
            tint = deviceAccent(deviceType, local = badgeEmphasized)
        )
        Spacer(Modifier.height(4.dp))
        Text(
            text = deviceName,
            style = MaterialTheme.typography.labelMedium,
            fontWeight = FontWeight.Bold,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
        Surface(
            color = if (badgeEmphasized) {
                MaterialTheme.colorScheme.primaryContainer
            } else {
                MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.7f)
            },
            shape = RoundedCornerShape(50)
        ) {
            Text(
                text = badge,
                style = MaterialTheme.typography.labelSmall,
                fontWeight = FontWeight.SemiBold,
                color = if (badgeEmphasized) {
                    MaterialTheme.colorScheme.onPrimaryContainer
                } else {
                    MaterialTheme.colorScheme.onSecondaryContainer
                },
                modifier = Modifier.padding(horizontal = 8.dp, vertical = 2.dp)
            )
        }
    }
}

@Composable
private fun SimpleConnectionDashboard(
    title: String,
    subtitle: String,
    isConnected: Boolean,
    connectedDeviceLabel: String?,
    connectedDeviceType: DeviceType? = null,
    selfDeviceName: String,
    selfDeviceType: DeviceType,
    onOpenTransfer: () -> Unit,
    onQuickTest: () -> Unit,
    icon: ThemeIconKind = ThemeIconKind.USB,
    isTesting: Boolean = false,
    canTest: Boolean = true,
    diagnostics: (@Composable () -> Unit)? = null
) {
    val safeRemote = connectedDeviceLabel?.takeIf { it.isNotBlank() } ?: "Dispositivo remoto"
    Card(
        colors = CardDefaults.cardColors(
            containerColor = if (isConnected) {
                MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.45f)
            } else {
                MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
            }
        ),
        shape = RoundedCornerShape(20.dp),
        border = androidx.compose.foundation.BorderStroke(
            1.dp,
            if (isConnected) MaterialTheme.colorScheme.primary.copy(alpha = 0.3f) else MaterialTheme.colorScheme.outlineVariant
        ),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(
            modifier = Modifier.padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Surface(
                        color = if (isConnected) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.surfaceVariant,
                        shape = CircleShape,
                        modifier = Modifier.size(36.dp)
                    ) {
                        Box(contentAlignment = Alignment.Center) {
                            if (isConnected) {
                                Text(
                                    text = "✓",
                                    style = MaterialTheme.typography.titleMedium,
                                    fontWeight = FontWeight.Bold,
                                    color = MaterialTheme.colorScheme.onTertiary
                                )
                            } else {
                                ThemeIcon(
                                    kind = icon,
                                    modifier = Modifier.size(20.dp),
                                    tint = MaterialTheme.colorScheme.onSurfaceVariant
                                )
                            }
                        }
                    }
                    Column {
                        Text(
                            text = title,
                            style = MaterialTheme.typography.titleMedium,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = when {
                                isTesting -> "Verificando conexión…"
                                isConnected -> "✓ Conectado · $safeRemote"
                                else -> "Listo para conectar"
                            },
                            style = MaterialTheme.typography.labelMedium,
                            fontWeight = FontWeight.SemiBold,
                            color = if (isConnected) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }

            Text(
                text = subtitle,
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )

            TwoWayHandshakeVisualizer(
                localDeviceName = selfDeviceName,
                localDeviceType = selfDeviceType,
                remoteDeviceName = safeRemote,
                remoteDeviceType = connectedDeviceType,
                isConnectionVerified = isConnected,
                isTesting = isTesting
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Button(
                    onClick = onOpenTransfer,
                    enabled = isConnected,
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF296D50), contentColor = Color.White),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.weight(1.25f)
                ) {
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        ShareGlyph(modifier = Modifier.size(18.dp), tint = LocalContentColor.current)
                        Text("Enviar y recibir", fontWeight = FontWeight.Bold)
                    }
                }
                Button(
                    onClick = onQuickTest,
                    enabled = canTest && !isTesting,
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF664796), contentColor = Color.White),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        ActionLabel(ThemeIconKind.CHECK, if (isTesting) "Probando…" else "Probar conexión")
                    }
                }
            }

            diagnostics?.invoke()
        }
    }
}

@Composable
private fun ActionLabel(icon: ThemeIconKind, title: String) {
    Row(horizontalArrangement = Arrangement.spacedBy(7.dp), verticalAlignment = Alignment.CenterVertically) {
        ThemeIcon(kind = icon, modifier = Modifier.size(18.dp), tint = LocalContentColor.current)
        Text(title)
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun SimpleLan(
    server: LocalServerState,
    client: ClientUiState,
    autoTest: AutoTestUiState,
    peer: VerifiedPeer?,
    localName: String,
    localType: DeviceType,
    toggleServer: () -> Unit,
    discover: () -> Unit,
    changeTarget: (String) -> Unit,
    test: () -> Unit,
    connect: (DiscoveredServer) -> Unit,
    transfer: () -> Unit
) {
    var manual by remember { mutableStateOf(false) }
    var address by remember { mutableStateOf("") }
    val selected = client.discoveredServers.firstOrNull { "${it.host}:${it.port}" == client.targetAddress }
    val remoteType = client.remoteDeviceType ?: peer?.peerDeviceType ?: selected?.deviceType
    val remote = client.verifiedServerLabel ?: peer?.let { it.peerDeviceType.displayName(it.peerName) }
        ?: selected?.let { it.deviceType.displayName(it.deviceName) }
    val connected = client.canTransferFiles || peer != null

    val connection: @Composable () -> Unit = {
        Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
            SimpleConnectionDashboard(
                title = "Conexión LAN",
                subtitle = client.targetAddress.takeIf { it.isNotBlank() }?.let { "Destino LAN: $it" }
                    ?: "Conecta equipos en la misma red Wi-Fi o Ethernet.",
                isConnected = connected,
                connectedDeviceLabel = remote,
                connectedDeviceType = remoteType,
                selfDeviceName = localName,
                selfDeviceType = localType,
                onOpenTransfer = transfer,
                onQuickTest = {
                    if (client.targetAddress.isBlank()) {
                        address = ""
                        manual = true
                    } else test()
                },
                icon = ThemeIconKind.LAN,
                isTesting = client.isSending || autoTest.running
            ) {
                LanTestStatus(client, autoTest, peer)
            }
            Surface(
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = .55f),
                shape = RoundedCornerShape(16.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                FlowRow(
                    modifier = Modifier.padding(12.dp),
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalArrangement = Arrangement.spacedBy(5.dp),
                    itemVerticalAlignment = Alignment.CenterVertically
                ) {
                    Button(onClick = toggleServer, colors = ButtonDefaults.buttonColors(
                        containerColor = if (server.isRunning) MaterialTheme.colorScheme.error else Color(0xFF286593),
                        contentColor = if (server.isRunning) MaterialTheme.colorScheme.onError else Color.White
                    )) {
                        ActionLabel(if (server.isRunning) ThemeIconKind.STOP else ThemeIconKind.PLAY,
                            if (server.isRunning) "Detener servidor" else "Iniciar servidor")
                    }
                    Text(server.lastError ?: if (server.isRunning)
                        server.localAddresses.firstOrNull()?.let { "Tu IP: $it:${server.port}" } ?: "Servidor activo"
                        else "Servidor apagado", style = MaterialTheme.typography.bodySmall,
                        color = if (server.lastError != null) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
        }
    }
    val discovery: @Composable () -> Unit = {
        Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Dispositivos cercanos", style = MaterialTheme.typography.titleMedium)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                OutlinedButton(onClick = discover, enabled = !client.isDiscovering) {
                    ActionLabel(ThemeIconKind.SEARCH, if (client.isDiscovering) "Buscando…" else "Buscar LAN")
                }
                TextButton(onClick = { address = client.targetAddress; manual = true }) { Text("Conectar por IP") }
            }
            if (!client.isErrorBanner && (client.isDiscovering || (!connected && client.discoveredServers.isEmpty()))) {
                client.statusBanner?.let {
                    Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
            client.discoveredServers.forEach { item ->
                val color = deviceAccent(item.deviceType)
                Surface(color = color.copy(alpha = .12f),shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth().clickable { connect(item) }) {
                    Row(Modifier.padding(horizontal = 14.dp,vertical = 11.dp),
                        horizontalArrangement = Arrangement.spacedBy(10.dp),verticalAlignment = Alignment.CenterVertically) {
                        DeviceGlyph(item.deviceType,Modifier.size(27.dp),color)
                        Column(Modifier.weight(1f)) {
                            Text(item.deviceType.displayName(item.deviceName),style = MaterialTheme.typography.titleSmall)
                            Text("${item.host}:${item.port}",style = MaterialTheme.typography.bodySmall)
                        }
                        Text("Conectar",style = MaterialTheme.typography.labelLarge)
                    }
                }
            }
        }
    }
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        if (maxWidth >= 760.dp) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                Box(Modifier.weight(1f)) { discovery() }
                Box(Modifier.weight(1f)) { connection() }
            }
        } else {
            Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
                discovery()
                connection()
            }
        }
    }
    if (manual) AlertDialog(
        onDismissRequest = { manual = false },
        title = { Text("Conectar por IP") },
        text = { OutlinedTextField(address,{ address = it },label = { Text("IP o IP:puerto") },
            placeholder = { Text("192.168.1.20") },singleLine = true) },
        confirmButton = { Button(enabled = address.isNotBlank() && !client.isSending,onClick = {
            changeTarget(address.trim())
            manual = false
            test()
        }) { Text("Conectar") } },
        dismissButton = { TextButton(onClick = { manual = false }) { Text("Cancelar") } }
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun LanTestStatus(client: ClientUiState, test: AutoTestUiState, peer: VerifiedPeer?) {
    val ping = client.pingPassed || peer?.pingVerified == true
    val packet = client.packetPassed || peer?.packetVerified == true
    val error = test.error ?: client.statusBanner.takeIf { client.isErrorBanner }
    val status = when {
        test.running -> test.steps.getOrNull(test.currentStep)?.let { "En curso · $it" } ?: "En curso"
        error != null -> "Prueba fallida"
        ping && packet -> "Prueba completada"
        else -> "Pendiente de verificación"
    }
    Surface(
        color = if (error != null) MaterialTheme.colorScheme.errorContainer else MaterialTheme.colorScheme.surface,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Text("Estado de pruebas", style = MaterialTheme.typography.titleSmall)
            Text(status, style = MaterialTheme.typography.bodySmall)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(13.dp)) {
                Text(if (ping) "Ping ✓" else "Ping pendiente", style = MaterialTheme.typography.labelMedium)
                Text(if (packet) "SHA-256 ✓" else "SHA-256 pendiente", style = MaterialTheme.typography.labelMedium)
            }
            if (test.running && test.steps.isNotEmpty()) {
                LinearProgressIndicator(
                    progress = { (test.currentStep.toFloat() / test.steps.size).coerceIn(0f, 1f) },
                    modifier = Modifier.fillMaxWidth()
                )
            }
            error?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onErrorContainer) }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun ServerClientWorkbench(
    modifier: Modifier = Modifier,
    serverState: LocalServerState,
    deviceName: String,
    portInput: String,
    clientState: ClientUiState,
    autoTest: AutoTestUiState,
    receivedPackets: List<ReceivedTestPacket>,
    verifiedPeers: List<VerifiedPeer>,
    onDeviceNameChange: (String) -> Unit,
    onPortChange: (String) -> Unit,
    onToggleServer: () -> Unit,
    onRefreshIps: () -> Unit,
    onClearPackets: () -> Unit,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onDiscover: () -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onRunAutoTest: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onOpenTransfer: () -> Unit = {},
    localDeviceName: String,
    localDeviceType: DeviceType,
    advancedMode: Boolean = true
) {
    val contentModifier = if (advancedMode) modifier else modifier.verticalScroll(rememberScrollState())
    Column(
        modifier = contentModifier,
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        if (advancedMode && serverState.isRunning && serverState.port != CremaProtocol.DEFAULT_HTTP_PORT) {
            Text(
                "Usa el puerto ${CremaProtocol.DEFAULT_HTTP_PORT} para que la Wii U pueda encontrar este servidor por IP.",
                style = MaterialTheme.typography.bodySmall
            )
        }
        if (!advancedMode) {
            SimpleLan(
                serverState, clientState, autoTest, verifiedPeers.firstOrNull { it.isReady }, localDeviceName,
                localDeviceType, onToggleServer, onDiscover, onTargetChange, onRunAutoTest,
                onSelectDiscovered, onOpenTransfer
            )
        } else {
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
                itemVerticalAlignment = Alignment.CenterVertically
            ) {
                Button(onClick = onOpenTransfer) {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                        ShareGlyph(Modifier.size(18.dp), LocalContentColor.current)
                        Text("Enviar y recibir")
                    }
                }
                Text(
                    if (clientState.isConnectionVerified) "Conexión verificada" else "Conexión pendiente",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            BoxWithConstraints(modifier = Modifier.fillMaxWidth().weight(1f)) {
                val isWide = maxWidth >= 860.dp
                if (isWide) {
                    Row(
                        modifier = Modifier.fillMaxSize(),
                        horizontalArrangement = Arrangement.spacedBy(16.dp)
                    ) {
                        ServerPanel(
                            modifier = Modifier.weight(1f).fillMaxHeight(),
                            serverState = serverState,
                            deviceName = deviceName,
                            portInput = portInput,
                            receivedPackets = receivedPackets,
                            verifiedPeers = verifiedPeers,
                            onDeviceNameChange = onDeviceNameChange,
                            onPortChange = onPortChange,
                            onToggleServer = onToggleServer,
                            onRefreshIps = onRefreshIps,
                            onClearPackets = onClearPackets
                        )
                        ClientPanel(
                            modifier = Modifier.weight(1f).fillMaxHeight(),
                            clientState = clientState,
                            onTargetChange = onTargetChange,
                            onMessageChange = onMessageChange,
                            onSizeSelect = onSizeSelect,
                            onDiscover = onDiscover,
                            onSelectDiscovered = onSelectDiscovered,
                            onPing = onPing,
                            onSendPacket = onSendPacket,
                            onRunAutoTest = onRunAutoTest,
                            onPickAndUploadFile = onPickAndUploadFile,
                            onRefreshOutbox = onRefreshOutbox,
                            onDownloadOutbox = onDownloadOutbox,
                            advancedMode = true
                        )
                    }
                } else {
                    var selectedTab by remember { mutableIntStateOf(1) }
                    Column(modifier = Modifier.fillMaxSize()) {
                        PrimaryTabRow(selectedTabIndex = selectedTab) {
                            Tab(
                                selected = selectedTab == 0,
                                onClick = { selectedTab = 0 },
                                text = {
                                    val badge = if (receivedPackets.isNotEmpty()) " (${receivedPackets.size})" else ""
                                    Text("Servidor Local$badge")
                                }
                            )
                            Tab(
                                selected = selectedTab == 1,
                                onClick = { selectedTab = 1 },
                                text = {
                                    val okMark = if (clientState.isConnectionVerified) " ✓" else ""
                                    Text("Conexión y pruebas$okMark")
                                }
                            )
                        }
                        Spacer(Modifier.height(10.dp))
                        if (selectedTab == 0) {
                            ServerPanel(
                                modifier = Modifier.fillMaxWidth().weight(1f),
                                serverState = serverState,
                                deviceName = deviceName,
                                portInput = portInput,
                                receivedPackets = receivedPackets,
                                verifiedPeers = verifiedPeers,
                                onDeviceNameChange = onDeviceNameChange,
                                onPortChange = onPortChange,
                                onToggleServer = onToggleServer,
                                onRefreshIps = onRefreshIps,
                                onClearPackets = onClearPackets
                            )
                        } else {
                            ClientPanel(
                                modifier = Modifier.fillMaxWidth().weight(1f),
                                clientState = clientState,
                                onTargetChange = onTargetChange,
                                onMessageChange = onMessageChange,
                                onSizeSelect = onSizeSelect,
                                onDiscover = onDiscover,
                                onSelectDiscovered = onSelectDiscovered,
                                onPing = onPing,
                                onSendPacket = onSendPacket,
                                onRunAutoTest = onRunAutoTest,
                                onPickAndUploadFile = onPickAndUploadFile,
                                onRefreshOutbox = onRefreshOutbox,
                                onDownloadOutbox = onDownloadOutbox,
                                advancedMode = true
                            )
                        }
                    }
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun UsbCableScreen(
    modifier: Modifier = Modifier,
    usbState: UsbBridgeState,
    clientState: ClientUiState,
    verifiedPeers: List<VerifiedPeer>,
    onReconnectUsb: () -> Unit,
    onSetupAndroidToPc: (String) -> Unit,
    onSetupPcToAndroid: (String) -> Unit,
    onClearTunnels: (String) -> Unit,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onRunAutoTest: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onOpenTransfer: () -> Unit = {},
    localDeviceName: String,
    localDeviceType: DeviceType,
    advancedMode: Boolean = true
) {
    Column(
        modifier = modifier.verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        if (!advancedMode) {
            val usbPeer = verifiedPeers.firstOrNull {
                it.isReady && (it.peerIp == "127.0.0.1" || it.peerIp == "::1" || it.peerIp == "0:0:0:0:0:0:0:1")
            }
            SimpleConnectionDashboard(
                title = "Conexión por Cable USB",
                subtitle = "Conecta el celular y el PC por cable USB.",
                isConnected = clientState.canTransferFiles || usbPeer != null,
                connectedDeviceLabel = usbPeer?.peerName ?: clientState.verifiedServerLabel,
                connectedDeviceType = usbPeer?.peerDeviceType,
                selfDeviceName = localDeviceName,
                selfDeviceType = localDeviceType,
                onOpenTransfer = onOpenTransfer,
                onQuickTest = onRunAutoTest
            )

            if (usbState.isSupported) {
                UsbTunnelCard(
                    usbState = usbState,
                    onReconnect = onReconnectUsb,
                    onSetupAndroidToPc = onSetupAndroidToPc,
                    onSetupPcToAndroid = onSetupPcToAndroid,
                    onClearTunnels = onClearTunnels
                )
            }
        } else {
            ConnectionGuideCard(TransportKind.CABLE)

            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
                itemVerticalAlignment = Alignment.CenterVertically
            ) {
                Button(onClick = onOpenTransfer) {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                        ShareGlyph(Modifier.size(18.dp), LocalContentColor.current)
                        Text("Enviar y recibir")
                    }
                }
                Text(
                    if (clientState.isConnectionVerified) "Conexión verificada" else "Conexión pendiente",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            if (usbState.isSupported) {
                UsbTunnelCard(
                    usbState = usbState,
                    onReconnect = onReconnectUsb,
                    onSetupAndroidToPc = onSetupAndroidToPc,
                    onSetupPcToAndroid = onSetupPcToAndroid,
                    onClearTunnels = onClearTunnels
                )
            } else {
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f),
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(
                        modifier = Modifier.padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(4.dp)
                    ) {
                        Text(
                            text = "Conexión por Cable USB (ADB)",
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = "Este dispositivo no puede crear el túnel USB por sí mismo. Configúralo desde la app de PC (Detectar USB → Túnel PC → Android) y luego prueba aquí con 127.0.0.1:8765.",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }

            ConnectionTestModule(
                targetLabel = "Dirección USB (127.0.0.1:8765)",
                clientState = clientState,
                onRunAutoTest = onRunAutoTest,
                onTargetChange = onTargetChange,
                onMessageChange = onMessageChange,
                onSizeSelect = onSizeSelect,
                onPing = onPing,
                onSendPacket = onSendPacket,
                onPickAndUploadFile = onPickAndUploadFile,
                onRefreshOutbox = onRefreshOutbox,
                onDownloadOutbox = onDownloadOutbox,
                showHistory = true
            )
        }
    }
}

@Composable
private fun ConnectionTestModule(
    targetLabel: String,
    clientState: ClientUiState,
    onRunAutoTest: () -> Unit,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onPickAndUploadFile: () -> Unit = {},
    onRefreshOutbox: () -> Unit = {},
    onDownloadOutbox: (OutboxFileSummary) -> Unit = {},
    showHistory: Boolean = true
) {
    var mode by remember { mutableIntStateOf(0) }
    Card(
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
    ) {
        Column(
            modifier = Modifier.padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = "Pruebas de conexión",
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.Bold
            )

            OutlinedTextField(
                value = clientState.targetAddress,
                onValueChange = onTargetChange,
                label = { Text(targetLabel) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )

            PrimaryTabRow(selectedTabIndex = mode) {
                Tab(selected = mode == 0, onClick = { mode = 0 }, text = { Text("Automática") })
                if (showHistory) {
                    Tab(selected = mode == 1, onClick = { mode = 1 }, text = { Text("Avanzada") })
                }
            }

            if (mode == 0) {
                Button(
                    onClick = onRunAutoTest,
                    enabled = !clientState.isSending,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    ActionLabel(ThemeIconKind.CHECK, if (clientState.isSending) "Probando…" else "Probar conexión")
                }
                Text(
                    text = "La prueba automática envía 2 pings y paquetes de verificación de 64 B, 4 KB y 64 KB, y verifica la conexión.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            } else {
                OutlinedTextField(
                    value = clientState.packetMessage,
                    onValueChange = onMessageChange,
                    label = { Text("Mensaje del paquete") },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth()
                )

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text("Tamaño:", style = MaterialTheme.typography.labelMedium)
                    listOf(64 to "64 B", 4096 to "4 KB", 65536 to "64 KB").forEach { (bytes, label) ->
                        FilterChip(
                            selected = clientState.selectedSizeBytes == bytes,
                            onClick = { onSizeSelect(bytes) },
                            label = { Text(label) }
                        )
                    }
                }

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    OutlinedButton(
                        onClick = onPing,
                        enabled = !clientState.isSending,
                        modifier = Modifier.weight(1f)
                    ) {
                        Text(if (clientState.pingPassed) "Ping ✓" else "1. Ping")
                    }
                    Button(
                        onClick = onSendPacket,
                        enabled = !clientState.isSending,
                        modifier = Modifier.weight(1.4f)
                    ) {
                        Text(if (clientState.packetPassed) "2. Paquete ✓ (Reenviar)" else "2. Enviar paquete")
                    }
                }
            }

            Surface(
                color = if (clientState.isConnectionVerified) {
                    MaterialTheme.colorScheme.tertiaryContainer
                } else {
                    MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)
                },
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    val title = if (clientState.isConnectionVerified) {
                        "✓ Conexión exitosa con ${clientState.verifiedServerLabel ?: "servidor"}"
                    } else {
                        "Verificación local requerida"
                    }
                    Text(
                        text = title,
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = FontWeight.Bold,
                        color = if (clientState.isConnectionVerified) {
                            MaterialTheme.colorScheme.onTertiaryContainer
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        }
                    )
                    Text(
                        text = "Ping: ${if (clientState.pingPassed) "OK ✓" else "Pendiente"} · Paquete SHA-256: ${if (clientState.packetPassed) "OK ✓" else "Pendiente"}",
                        style = MaterialTheme.typography.bodySmall,
                        color = if (clientState.isConnectionVerified) {
                            MaterialTheme.colorScheme.onTertiaryContainer
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        }
                    )
                }
            }

            if (clientState.statusBanner != null) {
                Surface(
                    color = if (clientState.isErrorBanner) {
                        MaterialTheme.colorScheme.errorContainer
                    } else {
                        MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.7f)
                    },
                    shape = RoundedCornerShape(8.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = clientState.statusBanner,
                        style = MaterialTheme.typography.bodySmall,
                        color = if (clientState.isErrorBanner) {
                            MaterialTheme.colorScheme.onErrorContainer
                        } else {
                            MaterialTheme.colorScheme.onPrimaryContainer
                        },
                        modifier = Modifier.padding(10.dp)
                    )
                }
            }

            if (showHistory) {
                HorizontalDivider()

                Text(
                    text = "Historial de envíos (${clientState.sentHistory.size})",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.SemiBold
                )

                if (clientState.sentHistory.isEmpty()) {
                    Text(
                        text = "Ejecuta una prueba automática o avanzada para verificar la conexión.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else {
                    clientState.sentHistory.forEach { item ->
                        SentPacketCard(item)
                    }
                }
            }
        }
    }
}

@Composable
private fun BackButton(onBack: () -> Unit) {
    IconButton(
        onClick = onBack,
        modifier = Modifier.semantics { contentDescription = "Volver" }
    ) {
        ThemeIcon(
            kind = ThemeIconKind.BACK,
            modifier = Modifier.size(24.dp),
            tint = LocalContentColor.current
        )
    }
}

@Composable
private fun ShareGlyph(
    modifier: Modifier,
    tint: Color
) {
    Canvas(modifier = modifier) {
        val stroke = size.minDimension * 0.08f
        val w = size.width
        val h = size.height
        drawRoundRect(
            tint,
            topLeft = Offset(w * 0.15f, h * 0.55f),
            size = Size(w * 0.70f, h * 0.30f),
            cornerRadius = CornerRadius(w * 0.08f, w * 0.08f),
            style = Stroke(width = stroke)
        )
        drawLine(tint, start = Offset(w * 0.5f, h * 0.72f), end = Offset(w * 0.5f, h * 0.28f), strokeWidth = stroke)
        drawLine(tint, start = Offset(w * 0.5f, h * 0.28f), end = Offset(w * 0.34f, h * 0.44f), strokeWidth = stroke)
        drawLine(tint, start = Offset(w * 0.5f, h * 0.28f), end = Offset(w * 0.66f, h * 0.44f), strokeWidth = stroke)
    }
}

private fun Screen.notchPage(): NotchPage = when (this) {
    Screen.MODE_SELECT -> NotchPage("Cream Cloud", "Vincula tus dispositivos")
    Screen.CLOUD -> NotchPage("Nube", "Copias de seguridad")
    Screen.GOOGLE_DRIVE -> NotchPage("Google Drive", "Archivos y respaldos")
    Screen.LOCAL_TRANSPORT -> NotchPage("Conexión local", "Elige USB o LAN")
    Screen.LOCAL_USB -> NotchPage("Conexión USB", "Vinculación por cable")
    Screen.LOCAL_LAN -> NotchPage("Conexión LAN", "Dispositivos en tu red local")
    Screen.TRANSFER -> NotchPage("Enviar y recibir", "Transferencias e historial")
    Screen.CONFIG -> NotchPage("Ajustes", "Cream Cloud · $CREAM_CLOUD_VERSION")
    Screen.COVERS -> NotchPage("Carátulas", "Catálogo y descargas")
    Screen.SETTINGS -> NotchPage("Apariencia", "Temas y estilos")
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun TransferScreen(
    modifier: Modifier = Modifier,
    clientState: ClientUiState,
    serverReceivedFiles: List<TransferredFileRecord>,
    serverOutboxFiles: List<OutboxFileSummary>,
    serverRunning: Boolean,
    hostPeer: VerifiedPeer?,
    localDeviceType: DeviceType,
    onShareFileForClients: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onRemoveFromHistory: (String) -> Unit,
    onDeleteFile: (TransferredFileRecord) -> Unit,
    advancedMode: Boolean
) {
    val direct = clientState.canTransferFiles
    val canShare = serverRunning && hostPeer != null
    val remoteType = if (direct) clientState.remoteDeviceType else hostPeer?.peerDeviceType
    val remoteName = if (direct) clientState.verifiedServerLabel else hostPeer?.let { it.peerDeviceType.displayName(it.peerName) }
    var tab by remember { mutableStateOf("Recibidos") }
    var kind by remember { mutableStateOf("Todo") }
    var technical by remember { mutableStateOf(false) }
    val received = (serverReceivedFiles + clientState.clientTransferredFiles.filter {
        it.direction == TransferDirection.DOWNLOADED_FROM_SERVER
    }).sortedByDescending { it.timestamp }
    val delivered = clientState.clientTransferredFiles.filter { it.direction == TransferDirection.SENT_TO_SERVER }
    val dismissed = remember(clientState.targetAddress) { mutableStateListOf<String>() }
    val pending = if (direct) clientState.serverOutbox.filter { item ->
        item.id !in dismissed && received.none { it.id == item.id }
    } else emptyList()
    val accent = remoteType?.let { deviceAccent(it) } ?: MaterialTheme.colorScheme.primary

    Column(modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Surface(color = accent.copy(alpha = .13f), shape = RoundedCornerShape(16.dp), modifier = Modifier.fillMaxWidth()) {
            Column(Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    DeviceGlyph(remoteType ?: localDeviceType, Modifier.size(27.dp), accent)
                    Text(remoteName ?: if (serverRunning) "Esperando dispositivo" else "Sin conexión",
                        style = MaterialTheme.typography.titleMedium)
                }
                FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(onClick = if (direct) onPickAndUploadFile else onShareFileForClients,
                        enabled = (direct || canShare) && !clientState.isTransferringFile,
                        colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF296D50), contentColor = Color.White)) {
                        ShareGlyph(Modifier.size(16.dp), LocalContentColor.current)
                        Spacer(Modifier.width(7.dp))
                        Text(if (direct) "Enviar archivo" else "Compartir archivo")
                    }
                    if (direct && canShare) OutlinedButton(onClick = onShareFileForClients,
                        enabled = !clientState.isTransferringFile) { Text("Compartir para descarga") }
                    if (direct) TextButton(onClick = onRefreshOutbox) { Text("Actualizar") }
                }
                if (clientState.isTransferringFile) LinearProgressIndicator(Modifier.fillMaxWidth())
                clientState.transferBanner?.let { Text(it, style = MaterialTheme.typography.bodySmall) }
            }
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
            listOf("Recibidos", "Enviados", "Pendientes").forEach { label ->
                FilterChip(selected = tab == label, onClick = { tab = label },
                    label = { Text(if (label == "Pendientes" && pending.isNotEmpty()) "$label (${pending.size})" else label) })
            }
        }
        when (tab) {
            "Recibidos" -> {
                if (received.isNotEmpty()) FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf("Todo", "Multimedia", "Saves").forEach { name ->
                        FilterChip(selected = kind == name, onClick = { kind = name }, label = { Text(name) })
                    }
                }
                val visible = received.filter { kind == "Todo" || it.storageCategory == kind }
                if (visible.isEmpty()) Text("Todavía no hay archivos recibidos aquí.", style = MaterialTheme.typography.bodySmall)
                visible.forEach { record ->
                    TransferredFileCard(record, showTechnical = advancedMode,
                        onRemoveFromHistory = { onRemoveFromHistory(record.id) }, onDeleteFile = { onDeleteFile(record) })
                }
            }
            "Enviados" -> {
                if (delivered.isEmpty() && serverOutboxFiles.isEmpty()) Text("Todavía no hay archivos enviados.")
                delivered.forEach { record ->
                    TransferredFileCard(record, showTechnical = advancedMode,
                        onRemoveFromHistory = { onRemoveFromHistory(record.id) })
                }
                serverOutboxFiles.forEach { item ->
                    ListTransferSummary(item.filename, "Compartido para descarga", deviceAccent(localDeviceType, local = true))
                }
            }
            else -> {
                if (pending.isEmpty()) Text("No hay archivos pendientes.")
                pending.forEach { item ->
                    OutboxPendingRow(item = item, onDownload = onDownloadOutbox, onReject = { dismissed.add(item.id) })
                }
            }
        }
        if (advancedMode && clientState.sentHistory.isNotEmpty()) {
            TextButton(onClick = { technical = !technical }) {
                Text(if (technical) "Ocultar diagnóstico" else "Ver diagnóstico")
            }
            if (technical) clientState.sentHistory.forEach { SentPacketCard(it) }
        }
    }
}

@Composable
private fun ListTransferSummary(name: String, status: String, accent: Color) {
    Surface(color = accent.copy(alpha = .10f), shape = RoundedCornerShape(12.dp), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(horizontal = 14.dp, vertical = 10.dp)) {
            Text(name, style = MaterialTheme.typography.titleSmall)
            Text(status, style = MaterialTheme.typography.bodySmall)
        }
    }
}

@Composable
private fun OutboxPendingRow(
    item: OutboxFileSummary,
    onDownload: (OutboxFileSummary) -> Unit,
    onReject: () -> Unit = {}
) {
    Surface(
        color = MaterialTheme.colorScheme.surface,
        shape = RoundedCornerShape(8.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Row(
            modifier = Modifier.padding(8.dp),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = item.filename,
                    style = MaterialTheme.typography.labelLarge,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = "Pendiente por aceptar · ${item.sizeBytes} B",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            Button(onClick = { onDownload(item); onReject() }) {
                Text("Aceptar")
            }
            TextButton(onClick = onReject) {
                Text("Rechazar", color = MaterialTheme.colorScheme.error)
            }
        }
    }
}

@Composable
private fun TestShareDialog(
    clientState: ClientUiState,
    onDismiss: () -> Unit,
    onPickAndUpload: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit
) {
    val isUsbTarget = clientState.targetAddress.startsWith("127.0.0.1")
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("Cerrar") }
        },
        dismissButton = {},
        title = { Text("Enviar y recibir") },
        text = {
            Column(
                modifier = Modifier.verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Text(
                    text = "Destino",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.Bold
                )
                Surface(
                    color = if (clientState.canTransferFiles) {
                        MaterialTheme.colorScheme.tertiaryContainer
                    } else {
                        MaterialTheme.colorScheme.surfaceVariant
                    },
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(modifier = Modifier.padding(10.dp)) {
                        Text(
                            text = if (isUsbTarget) {
                                "Cable USB · ${clientState.targetAddress}"
                            } else {
                                "LAN · ${clientState.targetAddress}"
                            },
                            style = MaterialTheme.typography.labelLarge,
                            fontWeight = FontWeight.SemiBold
                        )
                        Text(
                            text = when {
                                clientState.canTransferFiles -> "✓ Listo para enviar/recibir"
                                clientState.isConnectionVerified -> "⏳ Esperando verificación mutua…"
                                else -> "Primero pasa la prueba de conexión."
                            },
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
                if (clientState.discoveredServers.isNotEmpty()) {
                    Text(
                        text = "Otras opciones descubiertas (LAN)",
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.SemiBold
                    )
                    clientState.discoveredServers.forEach { server ->
                        Surface(
                            color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.6f),
                            shape = RoundedCornerShape(8.dp),
                            modifier = Modifier.fillMaxWidth().clickable { onSelectDiscovered(server) }
                        ) {
                            Row(
                                modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp),
                                horizontalArrangement = Arrangement.spacedBy(8.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Box(
                                    modifier = Modifier
                                        .size(20.dp)
                                        .clip(CircleShape)
                                        .background(MaterialTheme.colorScheme.primaryContainer),
                                    contentAlignment = Alignment.Center
                                ) {
                                    Text("⊙", style = MaterialTheme.typography.labelSmall)
                                }
                                Text(
                                    text = "${server.deviceName} · ${server.host}:${server.port}",
                                    style = MaterialTheme.typography.bodySmall
                                )
                            }
                        }
                    }
                }
                HorizontalDivider()
                ClientTestTransferSection(
                    isConnectionVerified = clientState.isConnectionVerified,
                    canTransferFiles = clientState.canTransferFiles,
                    mutualVerified = clientState.mutualVerified,
                    isTransferring = clientState.isTransferringFile,
                    transferBanner = clientState.transferBanner,
                    onPickAndUpload = onPickAndUpload
                )
            }
        }
    )
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun UsbTunnelCard(
    usbState: UsbBridgeState,
    onReconnect: () -> Unit,
    onSetupAndroidToPc: (String) -> Unit,
    onSetupPcToAndroid: (String) -> Unit,
    onClearTunnels: (String) -> Unit
) {
    val usbReady = usbState.devices.any { it.state == "device" }
    Surface(
        color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f),
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "Conexión por Cable USB (ADB)",
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold
                    )
                    Text(
                        text = usbState.statusMessage,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                OutlinedButton(onClick = onReconnect, enabled = !usbState.isBusy) {
                    Text(if (usbState.isBusy) "Buscando..." else "Reconectar USB")
                }
            }

            if (usbReady) {
                Surface(
                    color = MaterialTheme.colorScheme.tertiaryContainer,
                    shape = RoundedCornerShape(8.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = "✓ USB listo — dispositivo autorizado detectado.",
                        style = MaterialTheme.typography.bodySmall,
                        fontWeight = FontWeight.SemiBold,
                        color = MaterialTheme.colorScheme.onTertiaryContainer,
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp)
                    )
                }
            }

            usbState.devices.forEach { dev ->
                val isAuthorized = dev.state == "device"
                FlowRow(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    Text(
                        text = "${dev.description} (${dev.serial}) [${dev.state}]",
                        style = MaterialTheme.typography.labelMedium,
                        modifier = Modifier.align(Alignment.CenterVertically)
                    )
                    OutlinedButton(
                        onClick = { onSetupAndroidToPc(dev.serial) },
                        enabled = isAuthorized && !usbState.isBusy
                    ) {
                        Text("Túnel Android → PC")
                    }
                    OutlinedButton(
                        onClick = { onSetupPcToAndroid(dev.serial) },
                        enabled = isAuthorized && !usbState.isBusy
                    ) {
                        Text("Túnel PC → Android")
                    }
                    if (usbState.activeReversePort != null || usbState.activeForwardLocalPort != null) {
                        TextButton(onClick = { onClearTunnels(dev.serial) }, enabled = !usbState.isBusy) {
                            Text("Cerrar túnel")
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ServerPanel(
    modifier: Modifier,
    serverState: LocalServerState,
    deviceName: String,
    portInput: String,
    receivedPackets: List<ReceivedTestPacket>,
    verifiedPeers: List<VerifiedPeer>,
    onDeviceNameChange: (String) -> Unit,
    onPortChange: (String) -> Unit,
    onToggleServer: () -> Unit,
    onRefreshIps: () -> Unit,
    onClearPackets: () -> Unit
) {
    Card(
        modifier = modifier,
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
    ) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = "Modo Servidor Local",
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.Bold
            )

            ConnectionGuideCard(TransportKind.LAN)

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                OutlinedTextField(
                    value = deviceName,
                    onValueChange = onDeviceNameChange,
                    label = { Text("Nombre del dispositivo") },
                    singleLine = true,
                    enabled = !serverState.isRunning,
                    modifier = Modifier.weight(1f)
                )
                OutlinedTextField(
                    value = portInput,
                    onValueChange = onPortChange,
                    label = { Text("Puerto") },
                    singleLine = true,
                    enabled = !serverState.isRunning,
                    modifier = Modifier.width(104.dp)
                )
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Button(
                    onClick = onToggleServer,
                    colors = if (serverState.isRunning) {
                        ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)
                    } else {
                        ButtonDefaults.buttonColors()
                    },
                    modifier = Modifier.weight(1f)
                ) {
                    ActionLabel(if (serverState.isRunning) ThemeIconKind.STOP else ThemeIconKind.PLAY,
                        if (serverState.isRunning) "Detener servidor" else "Iniciar servidor")
                }
                OutlinedButton(onClick = onRefreshIps) {
                    Text("Actualizar IP")
                }
            }

            Surface(
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.6f),
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(
                        text = serverState.statusMessage,
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = FontWeight.SemiBold
                    )
                    if (serverState.lastError != null) {
                        Text(
                            text = serverState.lastError,
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.error
                        )
                    }
                    SelectionContainer {
                        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            if (serverState.localAddresses.isEmpty()) {
                                Text(
                                    text = "Sin IP LAN (puedes conectar por USB con 127.0.0.1:${serverState.port})",
                                    style = MaterialTheme.typography.bodySmall
                                )
                            } else {
                                serverState.localAddresses.forEach { ip ->
                                    Text(
                                        text = "http://$ip:${serverState.port}",
                                        style = MaterialTheme.typography.bodyMedium,
                                        fontFamily = FontFamily.Monospace,
                                        fontWeight = FontWeight.Medium
                                    )
                                }
                            }
                        }
                    }
                }
            }

            val readyPeers = verifiedPeers.filter { it.isReady }
            if (readyPeers.isNotEmpty()) {
                Surface(
                    color = MaterialTheme.colorScheme.tertiaryContainer,
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                        Text(
                            text = "Conexión exitosa — Preparado para imágenes y archivos",
                            style = MaterialTheme.typography.labelLarge,
                            fontWeight = FontWeight.Bold,
                            color = MaterialTheme.colorScheme.onTertiaryContainer
                        )
                        readyPeers.forEach { peer ->
                            Text(
                                text = "✓ ${peer.peerName} (${peer.peerDeviceType.labelEs} · ${peer.peerIp}) pasó Ping + Paquete",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onTertiaryContainer
                            )
                        }
                    }
                }
            }

            HorizontalDivider()

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = "Paquetes de prueba recibidos (${receivedPackets.size})",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.SemiBold
                )
                if (receivedPackets.isNotEmpty()) {
                    TextButton(onClick = onClearPackets) {
                        Text("Limpiar todo")
                    }
                }
            }

            if (receivedPackets.isEmpty()) {
                Text(
                    text = "Aún no llegan paquetes de prueba.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            } else {
                receivedPackets.forEach { pkt ->
                    ReceivedPacketCard(pkt)
                }
            }
        }
    }
}

@Composable
private fun ReceivedPacketCard(pkt: ReceivedTestPacket) {
    Surface(
        color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.45f),
        shape = RoundedCornerShape(10.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Text(
                    text = "${pkt.senderName} (${pkt.senderDeviceType.labelEs})",
                    style = MaterialTheme.typography.labelLarge,
                    fontWeight = FontWeight.Bold
                )
                Text(
                    text = if (pkt.sha256Valid) "SHA-256 OK" else "SHA-256 ERROR",
                    style = MaterialTheme.typography.labelSmall,
                    fontWeight = FontWeight.Bold,
                    color = if (pkt.sha256Valid) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.error
                )
            }
            Text(text = pkt.message, style = MaterialTheme.typography.bodyMedium)
            Text(
                text = "IP: ${pkt.senderAddress} · ${pkt.payloadSizeBytes} B · ${pkt.receivedAt}",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}

@Composable
private fun ClientPanel(
    modifier: Modifier,
    clientState: ClientUiState,
    onTargetChange: (String) -> Unit,
    onMessageChange: (String) -> Unit,
    onSizeSelect: (Int) -> Unit,
    onDiscover: () -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit,
    onPing: () -> Unit,
    onSendPacket: () -> Unit,
    onRunAutoTest: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    advancedMode: Boolean = true
) {
    Card(
        modifier = modifier,
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface)
    ) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = "Modo Cliente",
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.Bold
            )

            ConnectionGuideCard(TransportKind.LAN)

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                OutlinedButton(
                    onClick = onDiscover,
                    enabled = !clientState.isDiscovering
                ) {
                    ActionLabel(ThemeIconKind.SEARCH, if (clientState.isDiscovering) "Buscando…" else "Buscar LAN")
                }
            }

            if (clientState.discoveredServers.isNotEmpty()) {
                FlowRow(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    clientState.discoveredServers.forEach { server ->
                        Surface(
                            color = MaterialTheme.colorScheme.secondaryContainer,
                            shape = RoundedCornerShape(8.dp),
                            modifier = Modifier.clickable { onSelectDiscovered(server) }
                        ) {
                            Text(
                                text = "${server.deviceName} · ${server.host}:${server.port}",
                                style = MaterialTheme.typography.labelMedium,
                                modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp)
                            )
                        }
                    }
                }
            }

            ConnectionTestModule(
                targetLabel = "IP:Puerto del servidor",
                clientState = clientState,
                onRunAutoTest = onRunAutoTest,
                onTargetChange = onTargetChange,
                onMessageChange = onMessageChange,
                onSizeSelect = onSizeSelect,
                onPing = onPing,
                onSendPacket = onSendPacket,
                onPickAndUploadFile = onPickAndUploadFile,
                onRefreshOutbox = onRefreshOutbox,
                onDownloadOutbox = onDownloadOutbox,
                showHistory = advancedMode
            )
        }
    }
}

@Composable
private fun SentPacketCard(item: SentPacketRecord) {
    Surface(
        color = if (item.success) {
            MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f)
        } else {
            MaterialTheme.colorScheme.errorContainer.copy(alpha = 0.45f)
        },
        shape = RoundedCornerShape(10.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Text(
                    text = item.targetUrl,
                    style = MaterialTheme.typography.labelLarge,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = if (item.success) "${item.roundTripMs} ms" else "FALLÓ",
                    style = MaterialTheme.typography.labelSmall,
                    fontWeight = FontWeight.Bold,
                    color = if (item.success) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.error
                )
            }
            Text(text = item.message, style = MaterialTheme.typography.bodyMedium)
            Text(
                text = "${item.summary} · ${item.payloadSizeBytes} B · ${item.sha256}",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }
    }
}
