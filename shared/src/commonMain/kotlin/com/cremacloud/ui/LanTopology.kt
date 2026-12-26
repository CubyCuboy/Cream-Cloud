package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Surface
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.LocalContentColor
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.material3.Text
import com.cremacloud.ui.FeedbackMaterialTextButton as TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.MotionDurationScale
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.unit.dp
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.VerifiedPeer
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive

internal data class LanBranch(
    val key: String, val name: String, val type: DeviceType, val endpoint: String?,
    val displayAddress: String? = endpoint, val discovered: DiscoveredServer? = null,
    val incomingPeer: VerifiedPeer? = null,
    val sharedProbe: com.cremacloud.core.DockProbeStatus? = incomingPeer?.dockProbe,
    val liveLatencyMs:Long?=incomingPeer?.liveLatencyMs,
    val verifiedSince:String?=incomingPeer?.verifiedAt,val recentOperations:List<com.cremacloud.testtransfer.PeerRecentTransfer> = emptyList()
) {
    val probeTarget: String? get() = endpoint ?: incomingPeer?.peerIp
}
enum class LinkQuality(private val labelKey: String) {
    UNKNOWN("ui_sin_datos_0601295f"), STABLE("ui_estable_e9c0f487"), WEAK("ui_debil_o_intermitente_8106ab10"), FAILED("ui_sin_respuesta_a54b21ac");

    val label: String get() = tr(labelKey)
}
internal enum class LinkTrip { OUTBOUND, RETURNING }

internal fun endpointHost(endpoint: String) = endpoint.substringAfter("://").substringBefore('/')
    .let { if (it.startsWith("[")) it.substringAfter('[').substringBefore(']') else it.substringBefore(':') }

internal fun confirmedLanListener(peer: VerifiedPeer, offers: List<DiscoveredServer>): DiscoveredServer? =
    offers.distinctBy { it.baseUrl }.singleOrNull {
        endpointHost(it.baseUrl) == endpointHost(peer.peerIp) &&
            it.deviceType == peer.peerDeviceType && it.deviceName.trim() == peer.peerName.trim() &&
            !isUsbConnectionTarget(it.baseUrl)
    }

internal fun lanBranches(client: ClientUiState, peers: List<VerifiedPeer>, listening: Boolean): List<LanBranch> {
    val endpoint = activeLanProbeTarget(client)
    val remoteType = client.remoteDeviceType
    val remoteName = client.verifiedServerLabel?.takeIf { it.isNotBlank() }
    val outbound = if (endpoint != null && remoteType != null && remoteName != null)
        LanBranch("out:$endpoint:$remoteName:$remoteType", remoteName, remoteType, endpoint,
            liveLatencyMs=client.liveLatencyMs, verifiedSince=client.verifiedSince,recentOperations=client.peerRecentActivity, sharedProbe = client.dockProbe ?: peers.firstOrNull { it.isReady &&
                !isUsbConnectionTarget(it.peerIp) && it.peerDeviceType == remoteType &&
                it.peerDeviceType.displayName(it.peerName) == remoteName &&
                endpointHost(it.peerIp) == endpointHost(endpoint) }?.dockProbe) else null
    val inbound = if (!listening) emptyList() else peers.filter {
        it.isReady && !isUsbConnectionTarget(it.peerIp) && (outbound == null ||
            endpointHost(it.peerIp) != endpointHost(endpoint.orEmpty()) ||
            it.peerDeviceType != remoteType || it.peerDeviceType.displayName(it.peerName) != remoteName)
    }.distinctBy { it.peerIp }.map {
        LanBranch("in:${it.peerIp}:${it.verifiedAt}", it.peerDeviceType.displayName(it.peerName), it.peerDeviceType, null, it.peerIp, incomingPeer = it)
    }
    return listOfNotNull(outbound) + inbound
}

internal fun classifyLan(samples: List<LanProbeResult>): LinkQuality {
    if (samples.isEmpty() || samples.any { it == LanProbeResult.Unavailable }) return LinkQuality.UNKNOWN
    val times = samples.filterIsInstance<LanProbeResult.Measured>().map { it.milliseconds }
    if (times.isEmpty()) return LinkQuality.FAILED
    return if (times.size != samples.size || times.average() >= 150 ||
        times.max() - times.min() >= 90) LinkQuality.WEAK else LinkQuality.STABLE
}

internal suspend fun testLanBranches(
    branches: List<LanBranch>,
    stillActive: (LanBranch) -> Boolean,
    probe: suspend (String) -> LanProbeResult,
    onTrip: suspend (String, LinkTrip) -> Unit,
    onQuality: (String, LinkQuality) -> Unit,
    wait: suspend (Long) -> Unit = {}
) {
    for (branch in branches.distinctBy { it.key }) {
        currentCoroutineContext().ensureActive()
        val address = branch.probeTarget
        if (address == null || isUsbConnectionTarget(address) || !stillActive(branch)) {
            onQuality(branch.key, LinkQuality.UNKNOWN)
            continue
        }
        val samples = mutableListOf<LanProbeResult>()
        for (sample in 0 until if (branch.incomingPeer == null) 3 else 1) {
            currentCoroutineContext().ensureActive()
            if (!stillActive(branch)) {
                samples.add(LanProbeResult.Unavailable)
                break
            }
            onTrip(branch.key, LinkTrip.OUTBOUND)
            wait(250)
            currentCoroutineContext().ensureActive()
            if (!stillActive(branch)) {
                samples.add(LanProbeResult.Unavailable)
                break
            }
            val response = probe(address)
            currentCoroutineContext().ensureActive()
            if (!stillActive(branch) || response == LanProbeResult.Unavailable) {
                samples.add(LanProbeResult.Unavailable)
                break
            }
            samples.add(response)
            if (response is LanProbeResult.Measured) onTrip(branch.key, LinkTrip.RETURNING)
            wait(250)
        }
        onQuality(branch.key, if (stillActive(branch)) classifyLan(samples) else LinkQuality.UNKNOWN)
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun LanTopology(
    name: String, type: DeviceType, branches: List<LanBranch>,
    checks: Map<String, LanCheck>,
    onProbe: (List<LanBranch>) -> Unit,
    cancelProbes: () -> Unit,
    heading: String = tr("ui_estado_de_conexion_lan_d86550b4"),
    onTransfer: (() -> Unit)? = null,
    status: String? = null,
    connecting: Boolean = false,
    server: Boolean = false,
    localAddress: String? = null,
    onDisconnect: ((LanBranch) -> Unit)? = null,
    onConnectFound: ((DiscoveredServer) -> Unit)? = null
) {
    var selectedKeys by remember { mutableStateOf(emptySet<String>()) }
    val testable = branches.filter { it.probeTarget != null }
    val selected = testable.filter { it.key in selectedKeys }
    val running = checks.values.any { it.running }
    val trip = testable.firstOrNull { checks[it.key]?.running == true }?.key?.let { it to LinkTrip.OUTBOUND }
    LaunchedEffect(testable.map { it.key }) {
        selectedKeys = selectedKeys.intersect(testable.map { it.key }.toSet())
    }
    fun run(selected: List<LanBranch>) {
        if (running) return
        onProbe(selected)
    }

    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text(tr("ui_conexion_lan_9da4f660"), style = MaterialTheme.typography.labelSmall)
        Text(heading, style = MaterialTheme.typography.titleMedium)
        Text(tr("ui_equipos_vinculados_para_probar_773702d3", branches.count { it.discovered == null }, testable.size),
            style = MaterialTheme.typography.bodySmall)
        if (connecting) LinearProgressIndicator(Modifier.fillMaxWidth())
        status?.let { Text(it, style = MaterialTheme.typography.bodySmall) }
        BoxWithConstraints(Modifier.fillMaxWidth()) {
            if (!type.isAndroid && maxWidth >= 610.dp) {
                LanDesktopMap(name, type, server, branches, checks, trip, running,
                    { run(listOf(it)) }, onConnectFound, localAddress, selectedKeys,
                    onSelect = { key ->
                        selectedKeys = if (key in selectedKeys) selectedKeys - key else selectedKeys + key
                    }, connecting = connecting, onDisconnect = onDisconnect)
            } else {
                LanCompactMap(name, type, server, localAddress, branches, checks, trip, running,
                    connecting, selectedKeys, onSelect = { key ->
                        selectedKeys = if (key in selectedKeys) selectedKeys - key else selectedKeys + key
                    }, onProbe = { run(listOf(it)) }, onConnectFound = onConnectFound, onDisconnect = onDisconnect)
            }
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilterChip(selected = testable.isNotEmpty() && selected.size == testable.size,
                enabled = testable.isNotEmpty() && !running,
                onClick = {
                    selectedKeys = if (selected.size == testable.size) emptySet() else testable.map { it.key }.toSet()
                }, label = { Text(tr("ui_seleccionar_todos_bffbf611")) })
            TextButton(enabled = !running && selected.isNotEmpty(), onClick = { run(selected) }) {
                Text(tr("ui_probar_seleccionados_24bf8868"))
            }
            Button(enabled = !running && testable.isNotEmpty(), onClick = { run(testable) }) { Text(tr("ui_probar_todos_17db729b")) }
            if (running) TextButton(onClick = cancelProbes) { Text(tr("ui_cancelar_prueba_2fbb0db3")) }
            if (onTransfer != null && branches.isNotEmpty()) TextButton(onClick = onTransfer) { Text(tr("ui_transferencias_89c62623")) }
        }
    }
}

private fun LayoutCoordinates.mapRect() = Rect(positionInRoot(),
    androidx.compose.ui.geometry.Size(size.width.toFloat(), size.height.toFloat()))

@Composable
private fun LanCompactMap(
    name: String, type: DeviceType, server: Boolean, localAddress: String?,
    branches: List<LanBranch>, checks: Map<String, LanCheck>, trip: Pair<String, LinkTrip>?,
    running: Boolean, connecting: Boolean, selectedKeys: Set<String>,
    onSelect: (String) -> Unit, onProbe: (LanBranch) -> Unit,
    onConnectFound: ((DiscoveredServer) -> Unit)?, onDisconnect: ((LanBranch) -> Unit)?
) {
    val scheme = MaterialTheme.colorScheme
    val tiles = remember { mutableStateMapOf<String, Rect>() }
    var origin by remember { mutableStateOf(Offset.Zero) }
    var hub by remember { mutableStateOf<Rect?>(null) }
    val activeProgress by animateFloatAsState(
        targetValue = if (trip?.second == LinkTrip.OUTBOUND) 1f else 0f,
        animationSpec = tween(150), label = tr("ui_pulso_lan_58290737")
    )
    LaunchedEffect(branches) { tiles.keys.retainAll(branches.map { it.key }.toSet()) }
    val shape = RoundedCornerShape(16.dp)
    BoxWithConstraints(
        Modifier.fillMaxWidth().clip(shape).background(scheme.surfaceContainerLow)
            .border(1.dp, scheme.outlineVariant, shape)
            .onGloballyPositioned { origin = it.positionInRoot() }
    ) {
        val columns = if (maxWidth >= 267.dp) 2 else 1
        val nodeWidth = ((maxWidth - 44.dp - (if (columns == 2) 18.dp else 0.dp)) / columns)
            .coerceIn(0.dp, 156.dp)
        Canvas(Modifier.matchParentSize()) {
            drawRect(Brush.radialGradient(
                colors = listOf(scheme.tertiaryContainer.copy(alpha = .46f), Color.Transparent),
                center = Offset(size.width * .5f, size.height * .25f),
                radius = maxOf(size.width, size.height).coerceAtLeast(1f) * .74f
            ))
            val spacing = 12.dp.toPx()
            var x = spacing
            while (x < size.width) {
                var y = spacing
                while (y < size.height) {
                    drawCircle(scheme.outline.copy(alpha = .26f), 1.dp.toPx(), Offset(x, y))
                    y += spacing
                }
                x += spacing
            }
            val source = hub ?: return@Canvas
            val dash = androidx.compose.ui.graphics.PathEffect.dashPathEffect(floatArrayOf(2.dp.toPx(), 4.dp.toPx()))
            branches.forEachIndexed { index, branch ->
                val tile = tiles[branch.key] ?: return@forEachIndexed
                val row = index / columns
                val centerCard = columns == 2 && index == branches.lastIndex && index % 2 == 0
                val left = index % columns == 0
                val quality = checks[branch.key]?.quality ?: LinkQuality.UNKNOWN
                val tone = when (quality) {
                    LinkQuality.STABLE -> Color(0xFF288454)
                    LinkQuality.WEAK -> Color(0xFFC37525)
                    LinkQuality.FAILED -> scheme.error
                    LinkQuality.UNKNOWN -> scheme.outline
                }
                val inset = with(this) { (6.dp + (row % 6).dp * 2).toPx() }
                val rail = if (left) inset else size.width - inset
                val sourceY = source.center.y + with(this) { (row % 6).dp.toPx() } * 2
                val points = if (centerCard) listOf(
                    Offset(source.center.x, source.bottom),
                    Offset(source.center.x, tile.top)
                ) else listOf(
                    Offset(if (left) source.left else source.right, sourceY),
                    Offset(rail + origin.x, sourceY),
                    Offset(rail + origin.x, tile.center.y),
                    Offset(if (left) tile.left else tile.right, tile.center.y)
                )
                val lengths = points.zipWithNext { a, b -> (b - a).getDistance() }
                val fullLength = lengths.sum()
                var traversed = 0f
                val terminalGap = if (quality == LinkQuality.FAILED) 11.dp.toPx() else 0f
                for ((i, distance) in lengths.withIndex()) {
                    val a = points[i] - origin
                    val b = points[i + 1] - origin
                    if (distance > 0f) {
                        val end = if (i == lengths.lastIndex) (1f - terminalGap / distance).coerceIn(0f, 1f) else 1f
                        drawLine(tone, a, a + (b - a) * end, 2.dp.toPx(), StrokeCap.Round, pathEffect = dash)
                        if (i == lengths.lastIndex && terminalGap > 0f) {
                            val cut = a + (b - a) * end
                            val r = 3.dp.toPx()
                            drawLine(tone, cut - Offset(r, r), cut + Offset(r, r), 1.5.dp.toPx())
                            drawLine(tone, cut - Offset(r, -r), cut + Offset(r, -r), 1.5.dp.toPx())
                        }
                        val pulse = fullLength * activeProgress
                        if (trip?.first == branch.key && pulse >= traversed && pulse < traversed + distance) {
                            drawCircle(tone, 3.5.dp.toPx(), a + (b - a) * ((pulse - traversed) / distance))
                        }
                    }
                    traversed += distance
                }
            }
        }
        Column(Modifier.fillMaxWidth().padding(horizontal = 22.dp, vertical = 14.dp),
            horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp)) {
            val hubColor = if (server) scheme.tertiaryContainer else scheme.primary
            Surface(Modifier.widthIn(max = 175.dp).onGloballyPositioned { hub = it.mapRect() },
                shape = RoundedCornerShape(14.dp), color = hubColor,
                contentColor = if (server) scheme.onTertiaryContainer else scheme.onPrimary) {
                Column(Modifier.padding(10.dp), horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(5.dp)) {
                    Text(if (server) tr("ui_servidor_07728991") else tr("ui_cliente_c5c7d5ee"), style = MaterialTheme.typography.labelSmall)
                    LanAddressBar(localAddress)
                    DeviceGlyph(type, Modifier.size(25.dp), LocalContentColor.current)
                    Text(name, style = MaterialTheme.typography.titleSmall, maxLines = 2)
                }
            }
            if (branches.isEmpty()) Text(tr("ui_no_hay_dispositivos_conectados_aac068eb"), style = MaterialTheme.typography.bodySmall)
            branches.chunked(columns).forEach { group ->
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(18.dp, Alignment.CenterHorizontally)) {
                    group.forEach { branch ->
                        key(branch.key) {
                            LanCompactNode(
                                branch, checks[branch.key]?.quality ?: LinkQuality.UNKNOWN,
                                trip?.takeIf { it.first == branch.key }?.second
                                    ?: LinkTrip.OUTBOUND.takeIf { checks[branch.key]?.running == true },
                                reading = checks[branch.key],
                                modifier = Modifier.width(nodeWidth)
                                    .onGloballyPositioned { tiles[branch.key] = it.mapRect() },
                                selected = branch.key in selectedKeys,
                                onSelect = if (branch.probeTarget != null) ({ onSelect(branch.key) }) else null,
                                onProbe = if (branch.probeTarget == null) null else ({ onProbe(branch) }),
                                canProbe = !running,
                                onConnect = onConnectFound, connecting = connecting,
                                onDisconnect = if (branch.probeTarget != null) onDisconnect?.let { close -> { close(branch) } } else null
                            )
                        }
                    }
                }
            }
        }
    }
}

internal val LocalShowLanAddresses = staticCompositionLocalOf { false }

@Composable
internal fun LanAddressBar(address: String?) {
    val showAll = LocalShowLanAddresses.current
    var revealed by remember(address, showAll) { mutableStateOf(showAll) }
    val clipboard = LocalClipboardManager.current
    val scheme = MaterialTheme.colorScheme
    if (address.isNullOrBlank()) {
        Text(tr("ui_ip_no_disponible_17e92f3f"), style = MaterialTheme.typography.labelSmall)
        return
    }
    Surface(shape = RoundedCornerShape(7.dp), color = scheme.surfaceContainerHigh, contentColor = scheme.onSurface) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(2.dp)) {
            IconButton(
                onClick = { revealed = !revealed },
                modifier = Modifier.size(38.dp).semantics { contentDescription = if (revealed) tr("ui_ocultar_ip_21fa483b") else tr("ui_mostrar_ip_1d031b7e") }
            ) {
                LanEyeGlyph(revealed, scheme.onSurface, Modifier.size(18.dp))
            }
            Text(if (revealed) address else tr("ui_ip_oculta_c476b4d2"), modifier = Modifier.weight(1f, fill = false)
                .padding(end = if (revealed) 0.dp else 6.dp), style = MaterialTheme.typography.labelSmall, maxLines = 2,
                overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis)
            if (revealed) IconButton(
                onClick = { clipboard.setText(AnnotatedString(address)) },
                modifier = Modifier.size(38.dp).semantics { contentDescription = tr("ui_copiar_ip_f7594419") }
            ) {
                InteriorGlyph(InteriorIcon.COPIAR, Modifier.size(17.dp), scheme.onSurface)
            }
        }
    }
}

@Composable
private fun LanEyeGlyph(revealed: Boolean, color: Color, modifier: Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val outline = androidx.compose.ui.graphics.Path().apply {
            moveTo(.06f * w, h / 2)
            quadraticTo(w / 2, .04f * h, .94f * w, h / 2)
            quadraticTo(w / 2, .96f * h, .06f * w, h / 2)
            close()
        }
        drawPath(outline, color, style = androidx.compose.ui.graphics.drawscope.Stroke(1.4.dp.toPx()))
        drawCircle(color, w * .13f)
        if (!revealed) drawLine(color, Offset(.1f * w, .12f * h), Offset(.9f * w, .88f * h),
            strokeWidth = 1.6.dp.toPx(), cap = StrokeCap.Round)
    }
}
@Composable
internal fun LanCompactNode(
    branch: LanBranch, quality: LinkQuality, phase: LinkTrip?, modifier: Modifier,
    selected: Boolean, onSelect: (() -> Unit)?, onProbe: (() -> Unit)?,
    canProbe: Boolean, onConnect: ((DiscoveredServer) -> Unit)?,
    connecting: Boolean, onDisconnect: (() -> Unit)?, reading: LanCheck? = null
) {
    val scheme = MaterialTheme.colorScheme
    var entered by remember(branch.key) { mutableStateOf(false) }
    LaunchedEffect(branch.key) { entered = true }
    val reduce=LocalReducedMotion.current
    val reveal by animateFloatAsState(if (entered||reduce) 1f else 0f, tween(if(reduce)0 else 190), label = tr("ui_equipo_lan_9f1ddf27"))
    val server = branch.key.startsWith("out:")
    val label = when (phase) {
        LinkTrip.OUTBOUND -> tr("ui_consultando_91b0cbe1")
        LinkTrip.RETURNING -> tr("ui_respuesta_recibida_ad06351d")
        null -> if (branch.discovered != null) tr("ui_disponible_264396ec") else reading?.label ?: tr("ui_sin_medir_4c58d8f9")
    }
    val tone = when (quality) {
        LinkQuality.STABLE -> Color(0xFF28734C)
        LinkQuality.WEAK -> Color(0xFF9C501B)
        LinkQuality.FAILED -> scheme.error
        LinkQuality.UNKNOWN -> if (server) scheme.onTertiaryContainer else scheme.onSurfaceVariant
    }
    val background = when {
        phase != null || selected -> scheme.secondaryContainer
        server -> scheme.tertiaryContainer
        else -> scheme.surface
    }
    val deviceInk = notchReadableInk(background)
    val shape = materialShape(RoundedCornerShape(13.dp))
    Surface(modifier.graphicsLayer { alpha = reveal; translationY = (1f - reveal) * 5.dp.toPx() }.clip(shape).then(
        if (onSelect == null) Modifier else Modifier.workspaceClickable(role = Role.Checkbox, onClick = onSelect)
            .semantics { this.selected = selected }
    ), shape = shape, color = background, contentColor = deviceInk,
        border = androidx.compose.foundation.BorderStroke(if (selected || server) 2.dp else 1.dp,
            if (selected) scheme.primary else tone.copy(alpha = .65f))) {
        Column(Modifier.padding(8.dp), horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                Text(label, color = tone, modifier = Modifier.weight(1f), maxLines = 2,
                    style = MaterialTheme.typography.labelSmall)
                if (branch.discovered == null) LanQualityBars(quality, tone)
                if (onDisconnect != null) TextButton(onClick = onDisconnect, contentPadding = PaddingValues(horizontal = 6.dp)) {
                    Text("×", modifier = Modifier.semantics { contentDescription = tr("ui_desvincular_2da94e06", branch.name) })
                }
            }
            LanAddressBar(branch.displayAddress)
            Box(Modifier.size(34.dp).background(deviceInk.copy(alpha = .09f), RoundedCornerShape(9.dp)),
                contentAlignment = Alignment.Center) {
                DeviceGlyph(branch.type, Modifier.size(25.dp), deviceInk)
            }
            Text(branch.name, maxLines = 2, overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis,
                textAlign = androidx.compose.ui.text.style.TextAlign.Center, style = MaterialTheme.typography.titleSmall)
            if (server) Text(tr("ui_servidor_07728991"), style = MaterialTheme.typography.labelSmall)
            branch.verifiedSince?.let{ stamp -> ConnectionAge(stamp)?.let{ Text(it,style=MaterialTheme.typography.labelSmall,maxLines=1) } }
            if (onProbe != null) TextButton(enabled = canProbe, onClick = onProbe, modifier = Modifier.fillMaxWidth()) { Text(tr("ui_probar_121b1ea9")) }
            if (onConnect != null) branch.discovered?.let { found ->
                TextButton(enabled = !connecting, onClick = { onConnect(found) }) { Text(tr("ui_conectar_7765ef2d")) }
            }
        }
    }
}

@Composable
private fun LanQualityBars(quality: LinkQuality, tone: Color) {
    // This grades measured link quality, not Wi-Fi RSSI, which a remote device does not expose.
    val bars = when (quality) {
        LinkQuality.STABLE -> 4
        LinkQuality.WEAK -> 2
        LinkQuality.FAILED, LinkQuality.UNKNOWN -> 0
    }
    Canvas(Modifier.size(22.dp, 13.dp).semantics {
        contentDescription = tr("ui_calidad_del_enlace_af284f9a") + quality.label
    }) {
        val segment = size.width / 6.5f
        for (i in 0 until 4) {
            val height = size.height * (.30f + .22f * i)
            val color = tone.copy(alpha = if (i < bars) 1f else .30f)
            drawLine(color, Offset(segment * (1f + 1.45f * i), size.height - height),
                Offset(segment * (1f + 1.45f * i), size.height - 1f),
                strokeWidth = segment * .76f, cap = StrokeCap.Round)
        }
    }
}
