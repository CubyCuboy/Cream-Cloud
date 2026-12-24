package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.ui.draw.clip
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.platform.LocalDensity
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

private const val MAP_PAGE = 6

internal fun lanRingPoints(count: Int): List<Offset> = if (count <= 0) emptyList() else List(count) { i ->
    val angle = -PI / 2 + (2 * PI * i / count)
    Offset(cos(angle).toFloat(), sin(angle).toFloat())
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun LanDesktopMap(
    name: String, type: DeviceType, server: Boolean, branches: List<LanBranch>,
    checks: Map<String, LanCheck>, trip: Pair<String, LinkTrip>?, running: Boolean,
    run: (LanBranch) -> Unit,
    onConnectFound: ((DiscoveredServer) -> Unit)?,
    localAddress: String?, selected: Set<String>, onSelect: (String) -> Unit,
    connecting: Boolean, onDisconnect: ((LanBranch) -> Unit)?
) {
    val colors = MaterialTheme.colorScheme
    var page by rememberSaveable { mutableIntStateOf(0) }
    val pageCount = (branches.size + MAP_PAGE - 1) / MAP_PAGE
    val pageIndex = page.coerceIn(0, (pageCount - 1).coerceAtLeast(0))
    val visible = branches.drop(pageIndex * MAP_PAGE).take(MAP_PAGE)
    val points = remember(visible.size) { lanRingPoints(visible.size) }
    val fraction by animateFloatAsState(if (trip?.second == LinkTrip.OUTBOUND) .92f else .08f, tween(210), label = tr("ui_pulso_lan_58290737"))

    val mapShape = RoundedCornerShape(17.dp)
    val textScale = LocalDensity.current.fontScale.coerceAtLeast(1f)
    BoxWithConstraints(Modifier.fillMaxWidth().height(610.dp + 210.dp * (textScale - 1f))
        .clip(mapShape).background(colors.surfaceContainerLow).border(1.dp, colors.outlineVariant, mapShape)) {
        val cardWidth = (maxWidth * .29f).coerceIn(174.dp, 218.dp)
        val cardHeight = 240.dp * textScale
        val radiusX = maxWidth / 2 - (cardWidth / 2 + 7.dp)
        val radiusY = maxHeight / 2 - (cardHeight / 2 + 7.dp)
        val centerX = maxWidth / 2
        val centerY = maxHeight / 2
        Canvas(Modifier.fillMaxSize()) {
            val center = Offset(size.width / 2, size.height / 2)
            val grid = 18.dp.toPx()
            val dot = 1.dp.toPx()
            for (x in 0..(size.width / grid).toInt()) for (y in 0..(size.height / grid).toInt()) {
                drawCircle(colors.outlineVariant.copy(alpha = .50f), dot, Offset(x * grid, y * grid))
            }
            points.forEachIndexed { i, point ->
                val branch = visible[i]
                val end = center + Offset(point.x * radiusX.toPx(), point.y * radiusY.toPx())
                val quality = checks[branch.key]?.quality
                val color = when (quality) {
                    LinkQuality.STABLE -> Color(0xFF298155)
                    LinkQuality.WEAK -> Color(0xFFB96526)
                    LinkQuality.FAILED -> colors.error
                    else -> colors.outline
                }
                val stroke = if (branch.key in selected) 3.dp.toPx() else 2.dp.toPx()
                val dash = PathEffect.dashPathEffect(floatArrayOf(3.dp.toPx(), 6.dp.toPx()))
                fun at(t: Float) = center + (end - center) * t
                if (quality == LinkQuality.FAILED) {
                    drawLine(color, center, at(.65f), stroke, StrokeCap.Round, pathEffect = dash)
                    drawLine(color, at(.78f), end, stroke, StrokeCap.Round, pathEffect = dash)
                } else drawLine(color, center, end, stroke, StrokeCap.Round, pathEffect = dash)
                if (trip?.first == branch.key) drawCircle(color, 4.dp.toPx(), at(fraction))
            }
        }
        Surface(Modifier.align(Alignment.Center).width(cardWidth),
            shape = RoundedCornerShape(14.dp),
            color = if (server) colors.tertiaryContainer else colors.primary,
            contentColor = if (server) colors.onTertiaryContainer else colors.onPrimary) {
            Column(Modifier.padding(8.dp), horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text(if (server) tr("ui_servidor_07728991") else tr("ui_cliente_c5c7d5ee"), style = MaterialTheme.typography.labelSmall)
                LanAddressBar(localAddress)
                DeviceGlyph(type, Modifier.size(28.dp), androidx.compose.material3.LocalContentColor.current)
                Text(name, maxLines = 2, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.titleSmall)
            }
        }
        visible.forEachIndexed { i, branch ->
            key(branch.key) {
                val point = points[i]
                val left by animateDpAsState(centerX + radiusX * point.x - cardWidth / 2, tween(210), label = tr("ui_nodo_lan_x_8e49d1a2"))
                val top by animateDpAsState(centerY + radiusY * point.y - cardHeight / 2, tween(210), label = tr("ui_nodo_lan_y_fa204e99"))
                val phase = trip?.takeIf { it.first == branch.key }?.second ?: LinkTrip.OUTBOUND.takeIf { checks[branch.key]?.running == true }
                LanCompactNode(
                    branch, checks[branch.key]?.quality ?: LinkQuality.UNKNOWN, phase,
                    modifier = Modifier.offset(left, top).width(cardWidth), reading = checks[branch.key],
                    selected = branch.key in selected,
                    onSelect = if (branch.probeTarget != null) ({ onSelect(branch.key) }) else null,
                    onProbe = if (branch.probeTarget != null) ({ run(branch) }) else null,
                    canProbe = !running, onConnect = onConnectFound, connecting = connecting,
                    onDisconnect = if (branch.probeTarget != null) onDisconnect?.let { close -> { close(branch) } } else null
                )
            }
        }
    }
    if (pageCount > 1) Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
        TextButton(enabled = pageIndex > 0, onClick = { page = pageIndex - 1 }) { Text(tr("ui_anterior_d97f1097")) }
        Text(tr("ui_de_8188d873", pageIndex + 1, pageCount), style = MaterialTheme.typography.labelMedium)
        TextButton(enabled = pageIndex + 1 < pageCount, onClick = { page = pageIndex + 1 }) { Text(tr("ui_siguiente_c4d83a3b")) }
    }
}
