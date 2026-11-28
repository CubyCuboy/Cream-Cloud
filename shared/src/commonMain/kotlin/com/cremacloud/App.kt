package com.cremacloud

import androidx.compose.foundation.background
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.isSystemInDarkTheme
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
import androidx.compose.material3.Button
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.PrimaryTabRow
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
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
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.FastOutSlowInEasing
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
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontFamily
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cremacloud.core.ConnectionNotificationInfo
import com.cremacloud.core.PlatformBackHandler
import com.cremacloud.core.deleteSavedFile
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.GameSystem
import com.cremacloud.core.GameTitle
import com.cremacloud.core.DownloadedCover
import com.cremacloud.core.loadCoverPreview
import com.cremacloud.core.LocalServerState
import com.cremacloud.core.ReceivedTestPacket
import com.cremacloud.core.SentPacketRecord
import com.cremacloud.core.UsbBridgeState
import com.cremacloud.core.VerifiedPeer
import com.cremacloud.core.setConnectionCloseHandler
import com.cremacloud.core.showDesktopNotification
import com.cremacloud.core.updateConnectionNotification
import com.cremacloud.core.notifyAndroid
import com.cremacloud.core.notifyArrivalVibration
import com.cremacloud.testtransfer.OutboxFileSummary
import com.cremacloud.testtransfer.PeerTransport
import com.cremacloud.testtransfer.TransferredFileRecord
import com.cremacloud.testtransfer.TransferDirection
import com.cremacloud.ui.AutoTestUiState
import com.cremacloud.ui.ClientTestTransferSection
import com.cremacloud.ui.ClientUiState
import com.cremacloud.ui.CremaCloudTheme
import com.cremacloud.ui.CremaCloudViewModel
import com.cremacloud.ui.DeviceGlyph
import com.cremacloud.ui.ReceiveConsentChoice
import com.cremacloud.ui.Screen
import com.cremacloud.ui.ServerTestTransferSection
import com.cremacloud.ui.StartupDestination
import com.cremacloud.ui.TransferredFileCard
import com.cremacloud.ui.UiMode
import com.cremacloud.ui.formatByteSize
import androidx.compose.material3.FloatingActionButton
import androidx.compose.ui.text.style.TextAlign
import java.util.Locale
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

private enum class HeaderStatus { SERVER, CABLE, NONE }

private enum class ThemeIconKind { SERVER, CLOUD, LAN, USB, SETTINGS, BACK }

@Composable
private fun ThemeIcon(
    kind: ThemeIconKind,
    modifier: Modifier,
    tint: Color
) {
    Canvas(modifier = modifier) {
        val stroke = size.minDimension * 0.07f
        when (kind) {
            ThemeIconKind.CLOUD -> {
                val w = size.width
                val h = size.height
                drawCircle(tint, radius = w * 0.28f, center = Offset(w * 0.35f, h * 0.58f))
                drawCircle(tint, radius = w * 0.22f, center = Offset(w * 0.55f, h * 0.42f))
                drawCircle(tint, radius = w * 0.20f, center = Offset(w * 0.72f, h * 0.58f))
                drawRoundRect(
                    tint,
                    topLeft = Offset(w * 0.22f, h * 0.52f),
                    size = Size(w * 0.62f, h * 0.28f),
                    cornerRadius = CornerRadius(w * 0.14f, h * 0.14f)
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
                drawRoundRect(tint, topLeft = Offset(x, y1), size = Size(rackW, rackH), cornerRadius = radius, style = Stroke(width = stroke))
                drawRoundRect(tint, topLeft = Offset(x, y2), size = Size(rackW, rackH), cornerRadius = radius, style = Stroke(width = stroke))
                val dotR = rackH * 0.12f
                val cx1 = x + rackW * 0.25f
                val cx2 = x + rackW * 0.75f
                val cy1 = y1 + rackH / 2f
                val cy2 = y2 + rackH / 2f
                drawCircle(tint, radius = dotR, center = Offset(cx1, cy1))
                drawCircle(tint, radius = dotR, center = Offset(cx2, cy1))
                drawCircle(tint, radius = dotR, center = Offset(cx1, cy2))
                drawCircle(tint, radius = dotR, center = Offset(cx2, cy2))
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
                        tint,
                        startAngle = startAngle,
                        sweepAngle = sweepAngle,
                        useCenter = false,
                        topLeft = Offset(cx - r, cy - r),
                        size = Size(r * 2f, r * 2f),
                        style = Stroke(width = stroke)
                    )
                }
                drawCircle(tint, radius = w * 0.075f, center = Offset(cx, cy))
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
                    tint,
                    topLeft = Offset(plugX, plugY),
                    size = Size(plugW, plugH),
                    cornerRadius = CornerRadius(plugW * 0.10f),
                    style = Stroke(width = stroke)
                )

                val pinW = plugW * 0.18f
                val pinH = plugH * 0.34f
                val pinY = plugY + plugH * 0.28f
                drawRoundRect(
                    tint,
                    topLeft = Offset(plugX + plugW * 0.20f, pinY),
                    size = Size(pinW, pinH),
                    cornerRadius = CornerRadius(pinW * 0.12f),
                    style = Stroke(width = stroke)
                )
                drawRoundRect(
                    tint,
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
                    tint,
                    topLeft = Offset(bodyX, bodyY),
                    size = Size(bodyW, bodyH),
                    cornerRadius = CornerRadius(bodyW * 0.12f),
                    style = Stroke(width = stroke)
                )

                val cableX = w / 2f
                val cableYStart = bodyY + bodyH
                val cableYEnd = h * 0.92f
                drawLine(
                    tint,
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
                        tint,
                        start = Offset(c.x + dx * rOuter, c.y + dy * rOuter),
                        end = Offset(c.x + dx * (rOuter + tooth), c.y + dy * (rOuter + tooth)),
                        strokeWidth = stroke * 1.7f,
                        cap = StrokeCap.Round
                    )
                }
                drawCircle(tint, radius = rInner, center = c, style = Stroke(width = stroke))
                drawCircle(tint, radius = rOuter, center = c, style = Stroke(width = stroke))
            }
            ThemeIconKind.BACK -> {
                val strokeW = size.minDimension * 0.09f
                val y = size.height / 2f
                val xStart = size.width * 0.82f
                val xEnd = size.width * 0.18f
                val head = size.minDimension * 0.16f
                drawLine(tint, start = Offset(xStart, y), end = Offset(xEnd, y), strokeWidth = strokeW)
                drawLine(tint, start = Offset(xEnd, y), end = Offset(xEnd + head, y - head * 0.7f), strokeWidth = strokeW)
                drawLine(tint, start = Offset(xEnd, y), end = Offset(xEnd + head, y + head * 0.7f), strokeWidth = strokeW)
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
fun App() {
    CremaCloudTheme(darkTheme = isSystemInDarkTheme()) {
        val vm: CremaCloudViewModel = viewModel { CremaCloudViewModel() }
        val serverState by vm.serverState.collectAsState()
        val receivedPackets by vm.receivedPackets.collectAsState()
        val verifiedPeers by vm.verifiedPeers.collectAsState()
        val usbState by vm.usbState.collectAsState()
        val clientState by vm.clientState.collectAsState()
        val lastConnection by vm.lastConnection.collectAsState()
        val deviceName by vm.deviceNameInput.collectAsState()
        val portInput by vm.portInput.collectAsState()
        val serverReceivedFiles by vm.serverReceivedFiles.collectAsState()
        val serverOutboxFiles by vm.serverOutboxFiles.collectAsState()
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
        val snackbarHostState = remember { SnackbarHostState() }
        val coroutineScope = rememberCoroutineScope()
        var wasVerified by remember { mutableStateOf(false) }
        val firstRunIsAndroid = vm.platformInfo.deviceType == DeviceType.ANDROID_CEMU
        var showFirstRunFolderDialog by remember {
            mutableStateOf(firstRunIsAndroid && vm.storageFolderLabel.value == null)
        }
        val hiddenIncomingIds = remember { mutableStateListOf<String>() }
        val incomingQueue = remember { mutableStateListOf<TransferredFileRecord>() }
        var lastSeenIncomingId by remember { mutableStateOf<String?>(null) }
        LaunchedEffect(serverReceivedFiles) {
            val newest = serverReceivedFiles.firstOrNull()
            if (newest != null && newest.id != lastSeenIncomingId &&
                newest.direction == TransferDirection.RECEIVED_FROM_CLIENT &&
                newest.id !in hiddenIncomingIds
            ) {
                lastSeenIncomingId = newest.id
                incomingQueue.add(newest)
                notifyArrivalVibration()
            }
        }
        LaunchedEffect(clientState.isConnectionVerified) {
            if (clientState.isConnectionVerified && !wasVerified) {
                snackbarHostState.showSnackbar("✓ Conexión exitosa — listo para pasar imágenes y archivos")
            }
            wasVerified = clientState.isConnectionVerified
        }

        // Notificación de estado de conexión (solo Android): muestra por dónde está conectado,
        // a dónde y permite cerrar la conexión desde la notificación.
        val transportForNotif = when (screen) {
            Screen.LOCAL_USB -> "USB (ADB)"
            Screen.LOCAL_LAN -> "LAN"
            else -> null
        }
        LaunchedEffect(clientState, serverState, usbState, screen) {
            if (transportForNotif != null) {
                updateConnectionNotification(
                    ConnectionNotificationInfo(
                        visible = true,
                        transportLabel = transportForNotif,
                        targetAddress = clientState.targetAddress,
                        verified = clientState.isConnectionVerified,
                        serverLabel = clientState.verifiedServerLabel,
                        deviceModelLabel = vm.platformInfo.defaultDeviceName
                    )
                )
            } else {
                updateConnectionNotification(
                    ConnectionNotificationInfo(
                        visible = false,
                        transportLabel = "",
                        targetAddress = "",
                        verified = false,
                        serverLabel = null,
                        deviceModelLabel = ""
                    )
                )
            }
        }
        LaunchedEffect(Unit) {
            setConnectionCloseHandler { vm.closeConnection() }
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

        // Notificación de escritorio al recibir una imagen/archivo de un cliente.
        var lastReceivedFileId by remember { mutableStateOf<String?>(null) }
        LaunchedEffect(serverReceivedFiles) {
            val newest = serverReceivedFiles.firstOrNull()
            if (newest != null && newest.id != lastReceivedFileId) {
                lastReceivedFileId = newest.id
                val typeLabel = newest.peerDeviceType?.let { DeviceType.fromWire(it).labelEs } ?: "dispositivo"
                val from = newest.peerDeviceName?.let { "de $it" } ?: "del cliente"
                showDesktopNotification(
                    title = "Nueva imagen recibida",
                    message = "${newest.filename} · $from ($typeLabel)",
                    onClick = { vm.openTransfer() }
                )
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
        LaunchedEffect(clientState.canTransferFiles, screen) {
            while (clientState.canTransferFiles && screen != Screen.TRANSFER) {
                delay(5000)
                vm.refreshServerOutbox()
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

        // El header siempre refleja el estado real de conexión, sin importar la pantalla.
        val headerStatus = when {
            clientState.targetAddress.startsWith("127.0.0.1") -> HeaderStatus.CABLE
            clientState.isConnectionVerified || serverState.isRunning || verifiedPeers.any { it.isReady } -> HeaderStatus.SERVER
            else -> HeaderStatus.NONE
        }

        Box(modifier = Modifier.fillMaxSize()) {
            PlatformBackHandler(
                enabled = screen != Screen.MODE_SELECT || pendingReceive != null || incomingQueue.isNotEmpty(),
                onBack = {
                    if (pendingReceive != null) {
                        vm.resolveReceive(ReceiveConsentChoice.DENY)
                    } else {
                        hiddenIncomingIds.clear()
                        incomingQueue.clear()
                        vm.goBack()
                    }
                }
            )
            Surface(
                modifier = Modifier.fillMaxSize(),
                color = MaterialTheme.colorScheme.background
            ) {
                Column(
                    modifier = Modifier
                        .fillMaxSize()
                        .safeContentPadding()
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    CremaHeader(
                        osName = vm.platformInfo.osDisplayName,
                        deviceTypeLabel = vm.platformInfo.deviceType.labelEs,
                        serverState = serverState,
                        isVerifiedAnywhere = clientState.isConnectionVerified || verifiedPeers.any { it.isReady },
                        onBack = if (screen != Screen.MODE_SELECT) {
                            {
                                // Al salir de una pantalla, limpiamos diálogos de consentimiento
                                // pendientes para que nunca queden overlays bloqueando la UI.
                                hiddenIncomingIds.clear()
                                incomingQueue.clear()
                                vm.goBack()
                            }
                        } else null,
                        statusStyle = headerStatus,
                        usbState = usbState,
                        clientState = clientState,
                        onOpenConnection = {
                            if (clientState.targetAddress.startsWith("127.0.0.1")) {
                                vm.selectUsb()
                            } else {
                                vm.selectLan()
                            }
                        },
                        onShare = vm::openTestShare,
                        isAndroidDevice = vm.platformInfo.deviceType == DeviceType.ANDROID_CEMU,
                        lastConnectionText = lastConnection?.let { lc ->
                            "Última: ${lc.transportLabel} · ${if (lc.success) "exitosa" else "fallida"} · ${lc.timestamp}"
                        }
                    )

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
                                onOpenCovers = vm::openCovers,
                                onStartupDestinationChange = vm::setStartupDestination,
                                onSave = { newName ->
                                    vm.updateDeviceName(newName)
                                    vm.goBack()
                                },
                                onNotify = { msg -> coroutineScope.launch { snackbarHostState.showSnackbar(msg) } },
                                onBack = vm::goBack
                            )

                            Screen.CLOUD -> CloudPlaceholder(onBack = vm::goBack)

                            Screen.COVERS -> CoversScreen(
                                query = coversQuery,
                                system = coversSystem,
                                results = coversResults,
                                downloaded = downloadedCovers,
                                status = coverStatus,
                                onQueryChange = vm::updateCoversQuery,
                                onSystemChange = vm::setCoversSystem,
                                onSearch = vm::searchCovers,
                                onDownloadTitle = vm::downloadCover,
                                onDownloadCode = vm::downloadCoverByCode,
                                onDownloadAll = { vm.downloadAllCovers(coversSystem) },
                                onDeleteCover = vm::deleteCover,
                                onDeleteAll = { vm.deleteAllCoversFor(coversSystem) }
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
                                clientState = clientState,
                                receivedPackets = receivedPackets,
                                verifiedPeers = verifiedPeers,
                                onDeviceNameChange = vm::updateDeviceName,
                                onPortChange = vm::updatePortInput,
                                onToggleServer = vm::toggleServer,
                                onRefreshIps = vm::refreshLocalIps,
                                onClearPackets = vm::clearReceivedPackets,
                                onTargetChange = vm::updateTargetAddress,
                                onMessageChange = vm::updatePacketMessage,
                                onSizeSelect = vm::selectPayloadSize,
                                onDiscover = vm::discoverLanServers,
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
                                hasVerifiedPeer = verifiedPeers.any { it.isReady } || clientState.canTransferFiles,
                                isServerDevice = vm.isHostDevice,
                                onShareFileForClients = vm::pickAndStageServerFile,
                                onPickAndUploadFile = vm::pickAndUploadTestFileToServer,
                                onRefreshOutbox = vm::refreshServerOutbox,
                                onDownloadOutbox = vm::requestDownload,
                                onSelectDiscovered = { vm.acceptDiscoveredServer(it) },
                                onRemoveFromHistory = vm::removeFromHistory,
                                onDeleteFile = vm::deleteFileAndRemove,
                                hiddenIncomingIds = hiddenIncomingIds.toList(),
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

            if (autoTest.visible && (screen == Screen.LOCAL_USB || screen == Screen.LOCAL_LAN)) {
                AutoTestOverlay(
                    state = autoTest,
                    localDeviceName = deviceName.ifBlank { vm.platformInfo.defaultDeviceName },
                    localDeviceType = vm.platformInfo.deviceType,
                    remoteDeviceName = verifiedPeers.firstOrNull { it.isReady }?.peerName
                        ?: clientState.verifiedServerLabel
                        ?: if (screen == Screen.LOCAL_USB) "PC / Celular" else "Dispositivo remoto",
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

            val currentIncoming = incomingQueue.firstOrNull()
            if (currentIncoming != null) {
                ArrivedFileDialog(
                    item = currentIncoming,
                    onAcceptOne = { incomingQueue.remove(currentIncoming) },
                    onAcceptAll = { incomingQueue.clear() },
                    onReject = {
                        hiddenIncomingIds.add(currentIncoming.id)
                        incomingQueue.remove(currentIncoming)
                    }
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
            text = "Elige el modo en que deseas conectar tus dispositivos.",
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
            subtitle = "Sincroniza partidas con Google Drive, WebDAV o FTP. Disponible próximamente.",
            onClick = onCloud,
            isPlaceholder = true,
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
    onClick: () -> Unit,
    isPlaceholder: Boolean = false,
    checked: Boolean = false,
    modifier: Modifier = Modifier
) {
    val contentColor = if (isPlaceholder) {
        MaterialTheme.colorScheme.onSurfaceVariant
    } else {
        MaterialTheme.colorScheme.onPrimaryContainer
    }
    Box(modifier = modifier) {
        Card(
            colors = CardDefaults.cardColors(
                containerColor = if (isPlaceholder) {
                    MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f)
                } else {
                    MaterialTheme.colorScheme.primaryContainer
                }
            ),
            shape = RoundedCornerShape(22.dp),
            modifier = Modifier.fillMaxSize().clickable { onClick() }
        ) {
            Column(
                modifier = Modifier.fillMaxSize().padding(20.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center
            ) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(16.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    ThemeIcon(
                        kind = icon,
                        modifier = Modifier.size(72.dp),
                        tint = contentColor
                    )
                    if (secondaryIcon != null) {
                        ThemeIcon(
                            kind = secondaryIcon,
                            modifier = Modifier.size(72.dp),
                            tint = contentColor
                        )
                    }
                }
                Spacer(Modifier.height(18.dp))
                Text(
                    text = title,
                    style = MaterialTheme.typography.headlineSmall,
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
            color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.6f),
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
                        text = "Enviar / Recibir imágenes",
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
private fun CloudPlaceholder(onBack: () -> Unit) {
    Surface(
        color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.45f),
        shape = RoundedCornerShape(16.dp),
        modifier = Modifier
            .fillMaxWidth()
            .fillMaxHeight()
    ) {
        Column(
            modifier = Modifier.padding(24.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.Center
        ) {
            ThemeIcon(
                kind = ThemeIconKind.CLOUD,
                modifier = Modifier.size(120.dp),
                tint = MaterialTheme.colorScheme.primary
            )
            Spacer(Modifier.height(16.dp))
            Text(
                text = "Nube — Próximamente",
                style = MaterialTheme.typography.titleLarge,
                fontWeight = FontWeight.Bold
            )
            Spacer(Modifier.height(8.dp))
            Text(
                text = "Podrás sincronizar tus partidas con servicios de nube como Google Drive, WebDAV (Nextcloud/NAS) o FTP/FTPS.",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center
            )
            Spacer(Modifier.height(6.dp))
            Text(
                text = "Esta funcionalidad estará disponible en una próxima versión. Por ahora usa las opciones de vinculación local.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.8f),
                textAlign = TextAlign.Center
            )
            Spacer(Modifier.height(16.dp))
            OutlinedButton(onClick = onBack) { Text("Volver") }
        }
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

    // Evita que el dispositivo remoto se muestre con el nombre del dispositivo local
    // (caso típico al probar contra el bucle local 127.0.0.1).
    val displayRemote = remoteDeviceName
        .takeIf { it.isNotBlank() && !it.equals(localDeviceName, ignoreCase = true) }
        ?: "Dispositivo remoto"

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
            tint = MaterialTheme.colorScheme.primary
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
    selfDeviceName: String,
    selfDeviceType: DeviceType,
    onOpenTransfer: () -> Unit,
    onQuickTest: () -> Unit,
    icon: ThemeIconKind = ThemeIconKind.USB,
    showServerControls: Boolean = false,
    serverRunning: Boolean = false,
    onToggleServer: () -> Unit = {},
    onDiscover: () -> Unit = {},
    isDiscovering: Boolean = false,
    serverStatus: String? = null,
    serverError: String? = null
) {
    // Evita mostrar el nombre local como si fuera el dispositivo remoto.
    val safeRemote = connectedDeviceLabel
        ?.takeIf { !it.equals(selfDeviceName, ignoreCase = true) }
        ?: "Dispositivo remoto"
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
                            text = if (isConnected) {
                                "✓ Conectado · $safeRemote"
                            } else {
                                "Listo para conectar"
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

            if (showServerControls) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Button(
                        onClick = onToggleServer,
                        colors = if (serverRunning) {
                            ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)
                        } else {
                            ButtonDefaults.buttonColors()
                        },
                        modifier = Modifier.weight(1f)
                    ) {
                        Text(if (serverRunning) "Detener servidor" else "Iniciar servidor")
                    }
                    OutlinedButton(
                        onClick = onDiscover,
                        enabled = !isDiscovering,
                        modifier = Modifier.weight(1f)
                    ) {
                        Text(if (isDiscovering) "Buscando..." else "Buscar LAN")
                    }
                }
                if (serverError != null) {
                    Text(
                        text = serverError,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error
                    )
                } else if (serverStatus != null) {
                    Text(
                        text = serverStatus,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
            }

            TwoWayHandshakeVisualizer(
                localDeviceName = selfDeviceName,
                localDeviceType = selfDeviceType,
                remoteDeviceName = safeRemote,
                isConnectionVerified = isConnected,
                isTesting = false
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Button(
                    onClick = onOpenTransfer,
                    enabled = isConnected,
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.weight(1.25f)
                ) {
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        ShareGlyph(modifier = Modifier.size(18.dp), tint = MaterialTheme.colorScheme.onPrimary)
                        Text("Enviar / Recibir", fontWeight = FontWeight.Bold)
                    }
                }
                OutlinedButton(
                    onClick = onQuickTest,
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text("Probar conexión", fontWeight = FontWeight.SemiBold)
                    }
                }
            }

            Surface(
                color = MaterialTheme.colorScheme.surface.copy(alpha = 0.7f),
                shape = RoundedCornerShape(12.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Text(
                    text = "La prueba envía datos de ida y vuelta. Si el otro dispositivo ya la superó, este quedará listo automáticamente sin repetirla.",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp)
                )
            }
        }
    }
}

@Composable
private fun ServerClientWorkbench(
    modifier: Modifier = Modifier,
    serverState: LocalServerState,
    deviceName: String,
    portInput: String,
    clientState: ClientUiState,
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
    Column(
        modifier = modifier.verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        if (!advancedMode) {
            SimpleConnectionDashboard(
                title = "Servidor Local (LAN)",
                subtitle = "Conecta dispositivos en la misma red Wi-Fi o Ethernet para pasar fotos, guardados y archivos al instante.",
                isConnected = clientState.canTransferFiles || verifiedPeers.any { it.isReady },
                connectedDeviceLabel = verifiedPeers.firstOrNull { it.isReady }?.peerName
                    ?: clientState.verifiedServerLabel
                    ?: "Dispositivo remoto",
                selfDeviceName = localDeviceName,
                selfDeviceType = localDeviceType,
                onOpenTransfer = onOpenTransfer,
                onQuickTest = onRunAutoTest,
                icon = ThemeIconKind.LAN,
                showServerControls = true,
                serverRunning = serverState.isRunning,
                onToggleServer = onToggleServer,
                onDiscover = onDiscover,
                isDiscovering = clientState.isDiscovering,
                serverStatus = serverState.statusMessage,
                serverError = serverState.lastError
            )

            if (clientState.discoveredServers.isNotEmpty()) {
                Text(
                    text = "Dispositivos en tu red LAN",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.Bold
                )
                clientState.discoveredServers.forEach { server ->
                    Surface(
                        color = MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.5f),
                        shape = RoundedCornerShape(12.dp),
                        modifier = Modifier.fillMaxWidth().clickable { onSelectDiscovered(server) }
                    ) {
                        Row(
                            modifier = Modifier.padding(14.dp),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Column {
                                Text(
                                    text = server.deviceName,
                                    style = MaterialTheme.typography.titleSmall,
                                    fontWeight = FontWeight.Bold
                                )
                                Text(
                                    text = "IP: ${server.host}:${server.port}",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant
                                )
                            }
                            Button(onClick = { onSelectDiscovered(server) }, shape = RoundedCornerShape(8.dp)) {
                                Text("Aceptar")
                            }
                        }
                    }
                }
            }
        } else {
            OutlinedButton(onClick = onOpenTransfer, modifier = Modifier.fillMaxWidth()) {
                Text("⇄ Enviar / Recibir imágenes")
            }
            BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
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
                    var selectedTab by remember { mutableIntStateOf(0) }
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
                                    Text("Conectar / Probar$okMark")
                                }
                            )
                        }
                        Spacer(Modifier.height(10.dp))
                        if (selectedTab == 0) {
                            ServerPanel(
                                modifier = Modifier.fillMaxSize(),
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
                                modifier = Modifier.fillMaxSize(),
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
private fun ConfigScreen(
    currentName: String,
    startupDestination: StartupDestination,
    uiMode: UiMode,
    onUiModeChange: (UiMode) -> Unit,
    receiveAlways: Boolean,
    onReceiveAlwaysChange: (Boolean) -> Unit,
    onClearTransferHistory: () -> Unit,
    onRescanSharedFolder: () -> Unit,
    onOpenSavesFolder: () -> Boolean,
    storageFolderLabel: String?,
    onPickStorageFolder: () -> Unit,
    onOpenCovers: () -> Unit,
    onStartupDestinationChange: (StartupDestination) -> Unit,
    onSave: (String) -> Unit,
    onNotify: (String) -> Unit,
    onBack: () -> Unit
) {
    var name by remember { mutableStateOf(currentName) }
    Surface(
        color = MaterialTheme.colorScheme.surface,
        shape = RoundedCornerShape(16.dp),
        modifier = Modifier
            .fillMaxWidth()
            .fillMaxHeight()
    ) {
        Column(
            modifier = Modifier.padding(20.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            Text(
                text = "Configuración",
                style = MaterialTheme.typography.headlineSmall,
                fontWeight = FontWeight.Bold
            )
            Text(
                text = "Nombre del dispositivo",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold
            )
            OutlinedTextField(
                value = name,
                onValueChange = { name = it },
                label = { Text("Nombre") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )

            HorizontalDivider()

            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Text(
                    text = "Al iniciar la app",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.SemiBold
                )
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant,
                    shape = RoundedCornerShape(50)
                ) {
                    Text(
                        text = "Opcional",
                        style = MaterialTheme.typography.labelSmall,
                        fontWeight = FontWeight.SemiBold,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp)
                    )
                }
            }
            Text(
                text = "Elegir adónde abrir la app es opcional. Si no eliges, se abre el menú principal.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                StartupOptionRow(
                    label = StartupDestination.DEFAULT.labelEs,
                    selected = startupDestination == StartupDestination.DEFAULT,
                    onClick = { onStartupDestinationChange(StartupDestination.DEFAULT) }
                )

                // Grupo Local expandible: despliega las opciones internas (USB/LAN).
                var localExpanded by remember { mutableStateOf(startupDestination == StartupDestination.USB || startupDestination == StartupDestination.LAN) }
                val localSelected = startupDestination == StartupDestination.USB || startupDestination == StartupDestination.LAN
                Surface(
                    color = if (localSelected) {
                        MaterialTheme.colorScheme.primaryContainer
                    } else {
                        MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.4f)
                    },
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier
                        .fillMaxWidth()
                        .clickable { localExpanded = !localExpanded }
                ) {
                    Row(
                        modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(12.dp)
                    ) {
                        Text(
                            text = if (localSelected) "●" else "○",
                            style = MaterialTheme.typography.bodyLarge,
                            color = if (localSelected) {
                                MaterialTheme.colorScheme.primary
                            } else {
                                MaterialTheme.colorScheme.onSurfaceVariant
                            }
                        )
                        Text(
                            text = "Local",
                            style = MaterialTheme.typography.bodyMedium,
                            fontWeight = if (localSelected) FontWeight.SemiBold else FontWeight.Normal,
                            color = if (localSelected) {
                                MaterialTheme.colorScheme.onPrimaryContainer
                            } else {
                                MaterialTheme.colorScheme.onSurfaceVariant
                            },
                            modifier = Modifier.weight(1f)
                        )
                        Text(
                            text = if (localExpanded) "▲" else "▼",
                            style = MaterialTheme.typography.labelLarge,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
                AnimatedVisibility(
                    visible = localExpanded,
                    enter = expandVertically() + fadeIn(),
                    exit = shrinkVertically() + fadeOut()
                ) {
                    Column(
                        modifier = Modifier.padding(start = 20.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        StartupOptionRow(
                            label = StartupDestination.USB.labelEs,
                            selected = startupDestination == StartupDestination.USB,
                            onClick = { onStartupDestinationChange(StartupDestination.USB) }
                        )
                        StartupOptionRow(
                            label = StartupDestination.LAN.labelEs,
                            selected = startupDestination == StartupDestination.LAN,
                            onClick = { onStartupDestinationChange(StartupDestination.LAN) }
                        )
                    }
                }

                StartupOptionRow(
                    label = StartupDestination.CLOUD.labelEs,
                    selected = startupDestination == StartupDestination.CLOUD,
                    onClick = { onStartupDestinationChange(StartupDestination.CLOUD) }
                )
            }

            HorizontalDivider()

            Text(
                text = "Modo de interfaz",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold
            )
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                FilterChip(
                    selected = uiMode == UiMode.SIMPLE,
                    onClick = { onUiModeChange(UiMode.SIMPLE) },
                    label = { Text("Simple") }
                )
                FilterChip(
                    selected = uiMode == UiMode.ADVANCED,
                    onClick = { onUiModeChange(UiMode.ADVANCED) },
                    label = { Text("Avanzado") }
                )
            }
            Text(
                text = "El modo Simple muestra menos detalles. El modo Avanzado incluye historial de envíos, paquetes avanzados y pruebas personalizadas.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )

            HorizontalDivider()

            Text(
                text = "Entrada de imágenes / archivos",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold
            )
            Text(
                text = "Controla cómo aceptas los archivos que otros dispositivos te envían.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                FilterChip(
                    selected = !receiveAlways,
                    onClick = { onReceiveAlwaysChange(false) },
                    label = { Text("Preguntar siempre") }
                )
                FilterChip(
                    selected = receiveAlways,
                    onClick = { onReceiveAlwaysChange(true) },
                    label = { Text("Aceptar siempre") }
                )
            }

            Surface(
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f),
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(
                    modifier = Modifier.padding(12.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Text(
                        text = "Carpeta de destino",
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(
                        text = storageFolderLabel ?: "Descargas/CremaCloud (predeterminada)",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                    OutlinedButton(onClick = onPickStorageFolder, modifier = Modifier.fillMaxWidth()) {
                        Text("Elegir carpeta donde guardar los archivos")
                    }
                    Text(
                        text = "Se abrirá el explorador para que elijas la carpeta. Después, «Abrir carpeta» te llevará directo ahí.",
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
            }

            Surface(
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f),
                shape = RoundedCornerShape(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(
                    modifier = Modifier.padding(12.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Text(
                        text = "Carátulas de juegos",
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(
                        text = "Descarga carátulas de Wii U, Wii, DS y 3DS desde GameTDB en un menú propio.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                    OutlinedButton(onClick = onOpenCovers, modifier = Modifier.fillMaxWidth()) {
                        Text("Abrir menú de carátulas")
                    }
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                OutlinedButton(onClick = { onClearTransferHistory(); onNotify("Historial limpiado · los archivos descargados se conservan") }, modifier = Modifier.weight(1f)) {
                    Text("Limpiar historial")
                }
                OutlinedButton(onClick = { onRescanSharedFolder(); onNotify("Escanear y restaurar historial…") }, modifier = Modifier.weight(1f)) {
                    Text("Escanear y restaurar historial")
                }
            }
            Row(
                modifier = Modifier.fillMaxWidth()
            ) {
                OutlinedButton(
                    onClick = {
                        val ok = onOpenSavesFolder()
                        onNotify(
                            if (ok) {
                                "Abriendo carpeta de archivos recibidos."
                            } else {
                                "No se pudo abrir la carpeta. En Android, búscala en Descargas/CremaCloud."
                            }
                        )
                    },
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text("Abrir carpeta de archivos recibidos")
                }
            }

            HorizontalDivider()

            Button(
                onClick = { onSave(name.trim().ifEmpty { currentName }); onNotify("Configuración guardada") },
                modifier = Modifier.fillMaxWidth()
            ) {
                Text("Guardar cambios")
            }
            TextButton(onClick = onBack, modifier = Modifier.align(Alignment.End)) {
                Text("Volver")
            }
        }
    }
}

@Composable
private fun CoversScreen(
    query: String,
    system: GameSystem,
    results: List<GameTitle>,
    downloaded: List<DownloadedCover>,
    status: String?,
    onQueryChange: (String) -> Unit,
    onSystemChange: (GameSystem) -> Unit,
    onSearch: () -> Unit,
    onDownloadTitle: (GameTitle) -> Unit,
    onDownloadCode: (String) -> Unit,
    onDownloadAll: () -> Unit,
    onDeleteCover: (DownloadedCover) -> Unit,
    onDeleteAll: () -> Unit
) {
    val currentCovers = downloaded.filter { it.system == system }
    Column(
        modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Text(
            text = "Carátulas de juegos",
            style = MaterialTheme.typography.headlineSmall,
            fontWeight = FontWeight.Bold
        )
        Text(
            text = "Busca por nombre o código y descarga carátulas de Wii U, Wii, DS y 3DS desde GameTDB. Úsalas para que tus guardados no queden sin imagen.",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )

        Text(
            text = "Consola",
            style = MaterialTheme.typography.titleSmall,
            fontWeight = FontWeight.SemiBold
        )
        FlowRow(
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            GameSystem.entries.forEach { sys ->
                FilterChip(
                    selected = system == sys,
                    onClick = { onSystemChange(sys) },
                    label = { Text(sys.labelEs) }
                )
            }
        }

        OutlinedTextField(
            value = query,
            onValueChange = onQueryChange,
            label = { Text("Buscar por nombre o código") },
            placeholder = { Text("Ej. Splatoon · WUP-P-AXDE") },
            singleLine = true,
            modifier = Modifier.fillMaxWidth()
        )
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            Button(onClick = onSearch, modifier = Modifier.weight(1f)) { Text("Buscar") }
            OutlinedButton(onClick = { onDownloadCode(query) }, modifier = Modifier.weight(1f)) { Text("Descargar por código") }
        }

        status?.let {
            Text(
                text = it,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.primary
            )
        }

        if (results.isNotEmpty()) {
            HorizontalDivider()
            Text(
                text = "Resultados (${results.size})",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold
            )
            results.forEach { t ->
                Surface(
                    color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f),
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(10.dp),
                        modifier = Modifier.padding(10.dp)
                    ) {
                        DeviceGlyph(
                            deviceType = when (t.system) {
                                GameSystem.WIIU -> DeviceType.WIIU_APP
                                GameSystem.WII -> DeviceType.WIIU_PLUGIN
                                else -> DeviceType.ANDROID_CEMU
                            },
                            modifier = Modifier.size(28.dp),
                            tint = MaterialTheme.colorScheme.primary
                        )
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = t.name,
                                style = MaterialTheme.typography.labelLarge,
                                fontWeight = FontWeight.SemiBold
                            )
                            Text(
                                text = "${t.system.labelEs} · ${t.titleId}",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant
                            )
                        }
                        Button(onClick = { onDownloadTitle(t) }) { Text("Descargar") }
                    }
                }
            }
        }

        HorizontalDivider()
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            Button(onClick = onDownloadAll, modifier = Modifier.weight(1f)) {
                Text("Descargar todas (${system.labelEs})")
            }
            OutlinedButton(onClick = onDeleteAll, modifier = Modifier.weight(1f)) {
                Text("Borrar todas (${system.labelEs})")
            }
        }

        Text(
            text = "Descargadas (${currentCovers.size})",
            style = MaterialTheme.typography.titleSmall,
            fontWeight = FontWeight.SemiBold
        )
        if (currentCovers.isEmpty()) {
            Text(
                text = "Aún no hay carátulas descargadas para ${system.labelEs}.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        } else {
            currentCovers.forEach { cover ->
                val preview = remember(cover.path) { loadCoverPreview(cover.path) }
                Surface(
                    color = MaterialTheme.colorScheme.surface,
                    shape = RoundedCornerShape(10.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(10.dp),
                        modifier = Modifier.padding(8.dp)
                    ) {
                        if (preview != null) {
                            Image(
                                bitmap = preview,
                                contentDescription = cover.titleId,
                                contentScale = ContentScale.Crop,
                                modifier = Modifier.size(48.dp).clip(RoundedCornerShape(8.dp))
                            )
                        } else {
                            Box(
                                modifier = Modifier.size(48.dp).clip(RoundedCornerShape(8.dp)).background(MaterialTheme.colorScheme.surfaceVariant)
                            )
                        }
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = cover.name ?: cover.titleId,
                                style = MaterialTheme.typography.labelLarge,
                                fontWeight = FontWeight.SemiBold
                            )
                            Text(
                                text = "${cover.titleId} · ${formatByteSize(cover.bytes)}",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant
                            )
                        }
                        TextButton(onClick = { onDeleteCover(cover) }) {
                            Text("Borrar", color = MaterialTheme.colorScheme.error)
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun StartupOptionRow(
    label: String,
    selected: Boolean,
    onClick: () -> Unit
) {
    Surface(
        color = if (selected) {
            MaterialTheme.colorScheme.primaryContainer
        } else {
            MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.4f)
        },
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier
            .fillMaxWidth()
            .clickable { onClick() }
    ) {
        Row(
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Text(
                text = if (selected) "●" else "○",
                style = MaterialTheme.typography.bodyLarge,
                color = if (selected) {
                    MaterialTheme.colorScheme.primary
                } else {
                    MaterialTheme.colorScheme.onSurfaceVariant
                }
            )
            Text(
                text = label,
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal,
                color = if (selected) {
                    MaterialTheme.colorScheme.onPrimaryContainer
                } else {
                    MaterialTheme.colorScheme.onSurfaceVariant
                }
            )
        }
    }
}

@Composable
private fun UsbCableScreen(
    modifier: Modifier = Modifier,
    usbState: UsbBridgeState,
    clientState: ClientUiState,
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
            SimpleConnectionDashboard(
                title = "Conexión por Cable USB",
                subtitle = "Transfiere imágenes, fotos y guardados entre tu celular y tu PC por cable USB sin necesidad de Wi-Fi ni internet.",
                isConnected = clientState.canTransferFiles,
                connectedDeviceLabel = clientState.verifiedServerLabel ?: "PC / Celular",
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

            OutlinedButton(onClick = onOpenTransfer, modifier = Modifier.fillMaxWidth()) {
                Text("⇄ Enviar / Recibir imágenes")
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
                    Text(if (clientState.isSending) "Probando..." else "Iniciar prueba")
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
    Surface(
        onClick = onBack,
        shape = CircleShape,
        color = MaterialTheme.colorScheme.secondaryContainer,
        modifier = Modifier.size(44.dp)
    ) {
        Box(contentAlignment = Alignment.Center) {
            ThemeIcon(
                kind = ThemeIconKind.BACK,
                modifier = Modifier.size(24.dp),
                tint = MaterialTheme.colorScheme.onSecondaryContainer
            )
        }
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

@Composable
private fun CremaHeader(
    osName: String,
    deviceTypeLabel: String,
    serverState: LocalServerState,
    isVerifiedAnywhere: Boolean,
    onBack: (() -> Unit)? = null,
    statusStyle: HeaderStatus = HeaderStatus.SERVER,
    usbState: UsbBridgeState? = null,
    clientState: ClientUiState? = null,
    onOpenConnection: (() -> Unit)? = null,
    onShare: (() -> Unit)? = null,
    isAndroidDevice: Boolean = false,
    lastConnectionText: String? = null
) {
    Card(
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer),
        modifier = Modifier.fillMaxWidth()
    ) {
        Column(modifier = Modifier.padding(horizontal = 16.dp, vertical = 10.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                if (onBack != null) {
                    BackButton(onBack)
                }
                Text(
                    text = "Crema Cloud",
                    style = MaterialTheme.typography.headlineSmall,
                    fontWeight = FontWeight.Bold,
                    color = MaterialTheme.colorScheme.onPrimaryContainer,
                    modifier = Modifier.weight(1f)
                )
            }
            Spacer(Modifier.height(8.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = "$deviceTypeLabel · $osName",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onPrimaryContainer.copy(alpha = 0.8f),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f)
                )
                if (statusStyle != HeaderStatus.NONE) {
                    Spacer(Modifier.width(8.dp))
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                    when (statusStyle) {
                        HeaderStatus.SERVER -> {
                            if (isVerifiedAnywhere) {
                                Box(
                                    modifier = Modifier
                                        .clip(RoundedCornerShape(50))
                                        .background(MaterialTheme.colorScheme.tertiary)
                                        .padding(horizontal = 10.dp, vertical = 6.dp)
                                ) {
                                    Text(
                                        text = "LISTO",
                                        style = MaterialTheme.typography.labelMedium,
                                        fontWeight = FontWeight.Bold,
                                        color = MaterialTheme.colorScheme.onTertiary
                                    )
                                }
                            }
                            val pillColor = if (serverState.isRunning) {
                                MaterialTheme.colorScheme.secondary
                            } else {
                                MaterialTheme.colorScheme.surfaceVariant
                            }
                            val pillTextColor = if (serverState.isRunning) {
                                MaterialTheme.colorScheme.onSecondary
                            } else {
                                MaterialTheme.colorScheme.onSurfaceVariant
                            }
                            Box(
                                modifier = Modifier
                                    .clip(RoundedCornerShape(50))
                                    .background(pillColor)
                                    .padding(horizontal = 12.dp, vertical = 6.dp)
                            ) {
                                Text(
                                    text = if (serverState.isRunning) "SERVIDOR :${serverState.port}" else "SERVIDOR OFF",
                                    style = MaterialTheme.typography.labelMedium,
                                    fontWeight = FontWeight.SemiBold,
                                    color = pillTextColor
                                )
                            }
                        }
                        HeaderStatus.CABLE -> {
                            val cableConnected = (usbState?.devices?.any { it.state == "device" } == true) ||
                                (clientState != null && clientState.targetAddress.startsWith("127.0.0.1") && clientState.isConnectionVerified)
                            val container = if (cableConnected) MaterialTheme.colorScheme.tertiary else MaterialTheme.colorScheme.surfaceVariant
                            val content = if (cableConnected) MaterialTheme.colorScheme.onTertiary else MaterialTheme.colorScheme.onSurfaceVariant
                            val role = when {
                                cableConnected && isAndroidDevice -> "Eres cliente · Host: PC"
                                cableConnected -> "Eres host · Cliente: Android"
                                else -> null
                            }
                            Surface(
                                onClick = onOpenConnection ?: {},
                                enabled = onOpenConnection != null,
                                shape = RoundedCornerShape(50),
                                color = container
                            ) {
                                Column(
                                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp),
                                    verticalArrangement = Arrangement.spacedBy(2.dp)
                                ) {
                                    Text(
                                        text = if (cableConnected) "Conectado Cable USB" else "Cable USB",
                                        style = MaterialTheme.typography.labelMedium,
                                        fontWeight = FontWeight.Bold,
                                        color = content
                                    )
                                    if (role != null) {
                                        Text(
                                            text = role,
                                            style = MaterialTheme.typography.labelSmall,
                                            color = content.copy(alpha = 0.9f)
                                        )
                                    }
                                    if (!cableConnected && lastConnectionText != null) {
                                        Text(
                                            text = lastConnectionText,
                                            style = MaterialTheme.typography.labelSmall,
                                            color = content.copy(alpha = 0.75f)
                                        )
                                    }
                                }
                            }
                        }
                        HeaderStatus.NONE -> {}
                    }
                }
            }
        }
    }
}

@Composable
private fun ConnectionStatusChip(
    clientState: ClientUiState?,
    serverState: LocalServerState,
    isVerifiedAnywhere: Boolean,
    onClick: (() -> Unit)?
) {
    val isUsbTarget = clientState?.targetAddress?.startsWith("127.0.0.1") == true
    val verified = clientState?.isConnectionVerified == true || isVerifiedAnywhere
    val (text, color, contentColor) = when {
        verified && isUsbTarget -> Triple(
            "Conectado · Cable USB",
            MaterialTheme.colorScheme.tertiary,
            MaterialTheme.colorScheme.onTertiary
        )
        verified -> Triple(
            "Conectado · Local LAN",
            MaterialTheme.colorScheme.tertiary,
            MaterialTheme.colorScheme.onTertiary
        )
        isUsbTarget -> Triple(
            "Cable USB",
            MaterialTheme.colorScheme.surfaceVariant,
            MaterialTheme.colorScheme.onSurfaceVariant
        )
        serverState.isRunning -> Triple(
            "Local · SERVIDOR :${serverState.port}",
            MaterialTheme.colorScheme.secondary,
            MaterialTheme.colorScheme.onSecondary
        )
        clientState != null && clientState.targetAddress.isNotBlank() -> Triple(
            "Local · pendiente",
            MaterialTheme.colorScheme.surfaceVariant,
            MaterialTheme.colorScheme.onSurfaceVariant
        )
        else -> Triple(
            "Sin conexión",
            MaterialTheme.colorScheme.surfaceVariant,
            MaterialTheme.colorScheme.onSurfaceVariant
        )
    }
    Surface(
        onClick = onClick ?: {},
        enabled = onClick != null,
        shape = RoundedCornerShape(50),
        color = color
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.labelMedium,
            fontWeight = FontWeight.Bold,
            color = contentColor,
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp)
        )
    }
}

@Composable
private fun TransferScreen(
    modifier: Modifier = Modifier,
    clientState: ClientUiState,
    serverReceivedFiles: List<TransferredFileRecord>,
    serverOutboxFiles: List<OutboxFileSummary>,
    serverRunning: Boolean,
    hasVerifiedPeer: Boolean,
    isServerDevice: Boolean,
    onShareFileForClients: () -> Unit,
    onPickAndUploadFile: () -> Unit,
    onRefreshOutbox: () -> Unit,
    onDownloadOutbox: (OutboxFileSummary) -> Unit,
    onSelectDiscovered: (DiscoveredServer) -> Unit,
    onRemoveFromHistory: (String) -> Unit,
    onDeleteFile: (TransferredFileRecord) -> Unit,
    hiddenIncomingIds: List<String> = emptyList(),
    advancedMode: Boolean
) {
    LaunchedEffect(clientState.canTransferFiles) {
        if (clientState.canTransferFiles) {
            onRefreshOutbox()
            while (true) {
                delay(2500)
                onRefreshOutbox()
            }
        }
    }
    val isUsbTarget = clientState.targetAddress.startsWith("127.0.0.1")
    Column(
        modifier = modifier.verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Text(
            text = "Enviar / Recibir",
            style = MaterialTheme.typography.headlineSmall,
            fontWeight = FontWeight.Bold
        )
        Text(
            text = "Pantalla compartida para probar el envío y la recepción de imágenes y archivos entre dispositivos.",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )
        Surface(
            color = if (clientState.canTransferFiles) {
                MaterialTheme.colorScheme.tertiaryContainer
            } else {
                MaterialTheme.colorScheme.surfaceVariant
            },
            shape = RoundedCornerShape(12.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Text(
                    text = "Destino",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
                Text(
                    text = if (isUsbTarget) "Cable USB · ${clientState.targetAddress}" else "LAN · ${clientState.targetAddress}",
                    style = MaterialTheme.typography.titleSmall,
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
                        DeviceGlyph(
                            deviceType = server.deviceType,
                            modifier = Modifier.size(24.dp),
                            tint = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Text(
                            text = "${server.deviceName} · ${server.deviceType.labelEs} · ${server.host}:${server.port}",
                            style = MaterialTheme.typography.bodySmall
                        )
                    }
                }
            }
        }
        if (isServerDevice) {
            Surface(
                color = MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.5f),
                shape = RoundedCornerShape(12.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(
                        text = "Eres el servidor (host)",
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold
                    )
                    Text(
                        text = "Comparte archivos aquí y aparecerán como pendientes en el celular.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
            }
            Button(
                onClick = onShareFileForClients,
                enabled = serverRunning && hasVerifiedPeer,
                modifier = Modifier.fillMaxWidth()
            ) {
                Text("Compartir archivo hacia el celular")
            }
            if (serverOutboxFiles.isNotEmpty()) {
                Text(
                    text = "Enviados por ti (${serverOutboxFiles.size})",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.SemiBold
                )
                serverOutboxFiles.forEach { item ->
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
                                    text = "Enviado · Pendiente de descarga · ${item.sizeBytes} B",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant
                                )
                            }
                        }
                    }
                }
            }
        } else {
            ClientTestTransferSection(
                isConnectionVerified = clientState.isConnectionVerified,
                canTransferFiles = clientState.canTransferFiles,
                mutualVerified = clientState.mutualVerified,
                isTransferring = clientState.isTransferringFile,
                transferBanner = clientState.transferBanner,
                onPickAndUpload = onPickAndUploadFile
            )
        }
        HorizontalDivider()

        val activityFilter = remember { mutableStateOf("todos") }
        Text(
            text = "Actividad / Archivos",
            style = MaterialTheme.typography.titleSmall,
            fontWeight = FontWeight.SemiBold
        )
        FlowRow(
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            listOf(
                "todos" to "Todos",
                "enviados" to "Enviados",
                "recibidos" to "Recibidos",
                "pendientes" to "Pendientes"
            ).forEach { (key, label) ->
                FilterChip(
                    selected = activityFilter.value == key,
                    onClick = { activityFilter.value = key },
                    label = { Text(label) }
                )
            }
        }

        val sentRecords = clientState.clientTransferredFiles.filter { it.direction == TransferDirection.SENT_TO_SERVER }
        val receivedRecords = serverReceivedFiles.filter { it.id !in hiddenIncomingIds } + clientState.clientTransferredFiles.filter { it.direction == TransferDirection.DOWNLOADED_FROM_SERVER }
        val removedOutboxIds = remember { mutableStateListOf<String>() }
        val pendingItems = if (isServerDevice) {
            // El host no se descarga a sí mismo: sus compartidos ya se muestran arriba.
            emptyList<OutboxFileSummary>()
        } else {
            clientState.serverOutbox.filter { it.id !in removedOutboxIds }
        }

        when (activityFilter.value) {
            "enviados" -> {
                if (sentRecords.isEmpty()) {
                    Text(
                        text = "Aún no has enviado archivos.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else {
                    sentRecords.forEach { record -> TransferredFileCard(record, showTechnical = advancedMode, onRemoveFromHistory = { onRemoveFromHistory(record.id) }, onDeleteFile = { onDeleteFile(record) }) }
                }
            }
            "recibidos" -> {
                if (receivedRecords.isEmpty()) {
                    Text(
                        text = "Aún no has recibido archivos.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else {
                    receivedRecords.forEach { record -> TransferredFileCard(record, showTechnical = advancedMode, onRemoveFromHistory = { onRemoveFromHistory(record.id) }, onDeleteFile = { onDeleteFile(record) }) }
                }
            }
            "pendientes" -> {
                if (isServerDevice) {
                    Text(
                        text = "Eres el emisor: los archivos que compartiste aparecen en «Enviados por ti». El otro dispositivo decide si aceptarlos.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else if (pendingItems.isEmpty()) {
                    Text(
                        text = "No hay archivos pendientes por aceptar.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else {
                    pendingItems.forEach { item ->
                        OutboxPendingRow(
                            item = item,
                            onDownload = onDownloadOutbox,
                            onReject = { removedOutboxIds.add(item.id) }
                        )
                    }
                }
            }
            else -> {
                if (sentRecords.isEmpty() && receivedRecords.isEmpty() && pendingItems.isEmpty()) {
                    Text(
                        text = "Sin actividad todavía. Envía o comparte un archivo para empezar.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                } else {
                    if (!isServerDevice && pendingItems.isNotEmpty()) {
                        Text(
                            text = "Pendientes (${pendingItems.size})",
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.SemiBold
                        )
                        pendingItems.forEach { item ->
                            OutboxPendingRow(
                                item = item,
                                onDownload = onDownloadOutbox,
                                onReject = { removedOutboxIds.add(item.id) }
                            )
                        }
                    }
                    if (sentRecords.isNotEmpty()) {
                        Text(
                            text = "Enviados (${sentRecords.size})",
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.SemiBold
                        )
                        sentRecords.forEach { record -> TransferredFileCard(record, showTechnical = advancedMode, onRemoveFromHistory = { onRemoveFromHistory(record.id) }, onDeleteFile = { onDeleteFile(record) }) }
                    }
                    if (receivedRecords.isNotEmpty()) {
                        Text(
                            text = "Recibidos (${receivedRecords.size})",
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.SemiBold
                        )
                        receivedRecords.forEach { record -> TransferredFileCard(record, showTechnical = advancedMode, onRemoveFromHistory = { onRemoveFromHistory(record.id) }, onDeleteFile = { onDeleteFile(record) }) }
                    }
                }
            }
        }

        if (advancedMode) {
            HorizontalDivider()
            Text(
                text = "Historial de envíos (${clientState.sentHistory.size})",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold
            )
            if (clientState.sentHistory.isEmpty()) {
                Text(
                    text = "Ejecuta una prueba para verificar la conexión.",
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
        title = { Text("Enviar / Recibir (prueba compartida)") },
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
                    Text(if (serverState.isRunning) "Detener servidor" else "Iniciar servidor")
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
                    Text(if (clientState.isDiscovering) "Buscando..." else "Buscar LAN")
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
