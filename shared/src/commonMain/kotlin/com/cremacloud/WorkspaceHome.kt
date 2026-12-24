package com.cremacloud

import com.cremacloud.core.tr

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.tween
import androidx.compose.animation.core.animate
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.lerp as lerpRect
import androidx.compose.ui.layout.onPlaced
import androidx.compose.ui.layout.positionInParent
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import com.cremacloud.ui.workspaceSoundAction
import com.cremacloud.core.WorkspaceCue
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import com.cremacloud.ui.IconButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.cremacloud.ui.ButtonStyle
import com.cremacloud.ui.InteriorGlyph
import com.cremacloud.ui.InteriorIcon
import com.cremacloud.ui.LocalButtonStyle
import com.cremacloud.ui.LocalDecoration
import com.cremacloud.ui.LocalReducedMotion
import com.cremacloud.ui.materialShape
import com.cremacloud.ui.directionalDepth
import com.cremacloud.ui.panelFooter
import com.cremacloud.ui.GlassSurface
import com.cremacloud.ui.workspacePressFeedback

internal fun workspaceReadableInk(preferred: Color, surface: Color): Color {
    val a = preferred.compositeOver(surface).luminance() + .05f
    val b = surface.luminance() + .05f
    if (maxOf(a, b) / minOf(a, b) >= 4.5f) return preferred
    return if (1.05f / b >= b / .05f) Color.White else Color.Black
}

internal enum class WorkspaceDestination(private val labelKey: String, val icon: InteriorIcon) {
    HOME("ui_inicio_4f70d8c3", InteriorIcon.INICIO),
    LIBRARY("ui_biblioteca_497ac5c1", InteriorIcon.BIBLIOTECA),
    CONNECTIONS("ui_conexiones_bf843eaa", InteriorIcon.LAN),
    CLOUD("ui_nube_236ab8ed", InteriorIcon.NUBE),
    COVERS("ui_caratulas_b5f86887", InteriorIcon.GALERIA),
    TRANSFERS("ui_transferencias_89c62623", InteriorIcon.TRANSFERENCIAS),
    SETTINGS("ui_ajustes_9751f876", InteriorIcon.AJUSTES);

    val label: String get() = tr(labelKey)
}

internal fun workspaceNavigation(mobile: Boolean): List<WorkspaceDestination> = buildList {
    add(WorkspaceDestination.HOME)
    add(WorkspaceDestination.LIBRARY)
    add(WorkspaceDestination.CONNECTIONS)
    if (!mobile) add(WorkspaceDestination.CLOUD)
    add(WorkspaceDestination.SETTINGS)
}

internal data class WorkspaceNavigationPrefs(val visible: Boolean, val entries: List<WorkspaceDestination>) {
    val displayed: List<WorkspaceDestination> get() = if (visible) entries else emptyList()
}

internal fun decodeWorkspaceNavigation(value: String?, mobile: Boolean): List<WorkspaceDestination> {
    if (value == null) return workspaceNavigation(mobile)
    return value.split(',').mapNotNull { token ->
        if (token == "LAN") WorkspaceDestination.CONNECTIONS
        else WorkspaceDestination.entries.firstOrNull { it.name == token }
    }.distinct()
}

internal fun List<WorkspaceDestination>.moveNavEntry(destination: WorkspaceDestination, offset: Int): List<WorkspaceDestination> {
    val index = indexOf(destination)
    if (index < 0 || index + offset !in indices) return this
    return toMutableList().apply { add(index + offset, removeAt(index)) }
}

internal fun homeGridColumns(desktop: Boolean, widthDp: Int): Int = when {
    !desktop || widthDp < 345 -> 1
    widthDp < 680 -> 2
    else -> 3
}

/** The leading edge travels first; the trailing edge catches it before the soft landing. */
internal fun elasticNavFrame(from: Rect, to: Rect, fraction: Float, vertical: Boolean): Rect {
    val t = fraction.coerceIn(0f, 1f)
    if (t == 0f) return from
    if (t == 1f) return to
    val forward = if (vertical) to.center.y >= from.center.y else to.center.x >= from.center.x
    fun mix(a: Float, b: Float, weight: Float) = a + (b - a) * weight
    val head = FastOutSlowInEasing.transform((t / .75f).coerceIn(0f, 1f))
    val tail = FastOutSlowInEasing.transform(((t - .14f) / .61f).coerceIn(0f, 1f))
    val near = if (forward) tail else head
    val far = if (forward) head else tail
    val base = lerpRect(from, to, head)
    val stretched = if (vertical) Rect(base.left, mix(from.top, to.top, near), base.right, mix(from.bottom, to.bottom, far))
        else Rect(mix(from.left, to.left, near), base.top, mix(from.right, to.right, far), base.bottom)
    // Shrink along the travel axis, then relax at the same centre.
    val squeeze = .085f * (1f - (kotlin.math.abs(t - .85f) / .10f)).coerceIn(0f, 1f)
    return if (vertical) {
        val dy = stretched.height * squeeze
        Rect(stretched.left, stretched.top + dy, stretched.right, stretched.bottom - dy)
    } else {
        val dx = stretched.width * squeeze
        Rect(stretched.left + dx, stretched.top, stretched.right - dx, stretched.bottom)
    }
}

private class ElasticNavTrack {
    val slots = mutableStateMapOf<WorkspaceDestination, Rect>()
    var frame by mutableStateOf<Rect?>(null)
    var destination: WorkspaceDestination? = null
}

@Composable
private fun rememberElasticNavTrack(selected: WorkspaceDestination?, destinations: List<WorkspaceDestination>, vertical: Boolean): ElasticNavTrack {
    val track = remember { ElasticNavTrack() }
    val target = selected?.takeIf { it in destinations }?.let { track.slots[it] }
    val reduce=LocalReducedMotion.current
    LaunchedEffect(selected, target, vertical,reduce) {
        if (target == null) {
            track.frame = null
            track.destination = null
        } else {
            val start = track.frame
            val sameDestination = track.destination == selected
            track.destination = selected
            if (reduce || start == null || sameDestination || start == target) {
                track.frame = target
            } else {
                animate(0f, 1f, animationSpec = tween(400, easing = LinearEasing)) { step, _ ->
                    track.frame = elasticNavFrame(start, target, step, vertical)
                }
            }
        }
    }
    return track
}

private fun Modifier.elasticNavIndicator(track: ElasticNavTrack, tint: Color, seam: Color, aero: Boolean) = drawBehind {
    track.frame?.let { bounds ->
        val corner = CornerRadius(minOf(12.dp.toPx(), bounds.height / 2f, bounds.width / 2f))
        drawRoundRect(tint, bounds.topLeft, bounds.size, corner)
        if (aero) {
            val glow = Brush.verticalGradient(
                listOf(Color.White.copy(alpha = .28f), Color.Transparent),
                startY = bounds.top, endY = bounds.bottom
            )
            drawRoundRect(glow, bounds.topLeft, bounds.size, corner)
        }
        drawRoundRect(seam, bounds.topLeft, bounds.size, corner, style = Stroke(1.dp.toPx()))
    }
}

private fun Modifier.navSlot(track: ElasticNavTrack, destination: WorkspaceDestination) = onPlaced {
    val origin = it.positionInParent()
    val slot = Rect(origin.x, origin.y, origin.x + it.size.width, origin.y + it.size.height)
    if (track.slots[destination] != slot) track.slots[destination] = slot
}

@Composable
internal fun WorkspaceSidebar(destinations: List<WorkspaceDestination>, selected: WorkspaceDestination?, onNavigate: (WorkspaceDestination) -> Unit, modifier: Modifier) {
    val scheme = MaterialTheme.colorScheme
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val track = rememberElasticNavTrack(selected, destinations, vertical = true)
    Surface(modifier, shape = RoundedCornerShape(19.dp), color = scheme.surface,
        border = BorderStroke(1.dp, scheme.outlineVariant)) {
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(10.dp)
            .elasticNavIndicator(track, scheme.secondaryContainer, scheme.primary.copy(alpha = .21f), aero).selectableGroup(),
            verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(tr("ui_espacio_de_trabajo_18a783be"), Modifier.padding(start = 7.dp, top = 6.dp, bottom = 5.dp),
                style = MaterialTheme.typography.labelSmall, color = scheme.onSurfaceVariant, fontWeight = FontWeight.Bold)
            destinations.forEach { destination ->
                WorkspaceNavItem(destination, false, selected == destination, Modifier.fillMaxWidth().navSlot(track, destination)) { onNavigate(destination) }
            }
        }
    }
}

internal data class BottomNavSizing(val widthDp: Float, val scroll: Boolean, val compact: Boolean)

internal fun bottomNavSizing(availableDp: Float, count: Int, fontScale: Float): BottomNavSizing {
    if (count <= 0) return BottomNavSizing(0f, false, false)
    val scale = fontScale.coerceIn(1f, 2f)
    val share = ((availableDp - 3f * (count - 1)) / count).coerceAtLeast(0f)
    val minimum = 60f * scale
    val scroll = share < minimum
    val width = if (scroll) 74f * scale else share.coerceAtMost(143f * scale)
    return BottomNavSizing(width, scroll, width < 80f * scale)
}

@Composable
internal fun WorkspaceBottomNav(destinations: List<WorkspaceDestination>, selected: WorkspaceDestination?, onNavigate: (WorkspaceDestination) -> Unit, modifier: Modifier) {
    if (destinations.isEmpty()) return
    val scrollState = rememberScrollState()
    val scheme = MaterialTheme.colorScheme
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val track = rememberElasticNavTrack(selected, destinations, vertical = false)
    val scale = androidx.compose.ui.platform.LocalDensity.current.fontScale
    Surface(modifier, shape = RoundedCornerShape(topStart = 18.dp, topEnd = 18.dp),
        color = MaterialTheme.colorScheme.surface, shadowElevation = 2.dp) {
        BoxWithConstraints(Modifier.fillMaxWidth().navigationBarsPadding().padding(horizontal = 6.dp, vertical = 4.dp),
            contentAlignment = Alignment.Center) {
            val size = bottomNavSizing(maxWidth.value, destinations.size, scale)
            Row(Modifier.then(if (size.scroll) Modifier.horizontalScroll(scrollState) else Modifier)
                .height(IntrinsicSize.Min)
                .elasticNavIndicator(track, scheme.secondaryContainer, scheme.primary.copy(alpha = .21f), aero)
                .selectableGroup(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                destinations.forEach { destination ->
                    androidx.compose.runtime.key(destination) {
                        WorkspaceNavItem(destination, true, selected == destination,
                            Modifier.width(size.widthDp.dp).fillMaxHeight().navSlot(track, destination), compact = size.compact) { onNavigate(destination) }
                    }
                }
            }
        }
    }
}

@Composable
internal fun WorkspaceRecoveryControls(homeMissing: Boolean, settingsMissing: Boolean, onHome: () -> Unit, onSettings: () -> Unit) {
    val ink = androidx.compose.material3.LocalContentColor.current
    Row(horizontalArrangement = Arrangement.spacedBy(2.dp), verticalAlignment = Alignment.CenterVertically) {
        if (homeMissing) IconButton(onClick = onHome,
            modifier = Modifier.size(42.dp).semantics { contentDescription = tr("ui_ir_a_inicio_a19a8a83") }) {
            InteriorGlyph(InteriorIcon.INICIO, Modifier.size(20.dp), ink)
        }
        if (settingsMissing) IconButton(onClick = onSettings,
            modifier = Modifier.size(42.dp).semantics { contentDescription = tr("ui_abrir_ajustes_c75b554b") }) {
            InteriorGlyph(InteriorIcon.AJUSTES, Modifier.size(20.dp), ink)
        }
    }
}

@Composable
private fun WorkspaceNavItem(destination: WorkspaceDestination, mobile: Boolean, selected: Boolean,
    modifier: Modifier, compact: Boolean = false, onClick: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    val input = remember { MutableInteractionSource() }
    val focused by input.collectIsFocusedAsState()
    val hovered by input.collectIsHoveredAsState()
    val base = if (selected) scheme.secondaryContainer else scheme.surface
    val fill by animateColorAsState(
        if (hovered || focused) scheme.primary.copy(alpha = if (selected) .07f else .11f) else Color.Transparent,
        tween(160), label = "navigation highlight"
    )
    val ink = workspaceReadableInk(if (selected) scheme.onSecondaryContainer else scheme.onSurface, fill.compositeOver(base))
    val lift by animateFloatAsState(if (hovered && !mobile) -1.5f else 0f, tween(155), label = "navigation hover lift")
    val label = destination.label
    val shape = RoundedCornerShape(12.dp)
    val item = modifier.heightIn(min = if (mobile) 48.dp else 42.dp).clip(shape)
        .background(fill)
        .then(if (focused) Modifier.navFocusRing(scheme.primary) else Modifier)
        .selectable(selected, input, null, role = Role.Tab, onClick = workspaceSoundAction(if (selected) null else WorkspaceCue.TAB, onClick))
        .graphicsLayer { translationY = lift.dp.toPx() }
    if (mobile) Column(item.padding(horizontal = 2.dp, vertical = 4.dp), horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center) {
        InteriorGlyph(destination.icon, Modifier.size(if (compact) 20.dp else 23.dp), ink)
        Text(label, color = ink, style = MaterialTheme.typography.labelSmall.copy(fontSize = if (compact) 9.sp else 10.sp),
            fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal, maxLines = 2, overflow = TextOverflow.Ellipsis)
    } else Row(item.padding(horizontal = 8.dp, vertical = 7.dp), verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        InteriorGlyph(destination.icon, Modifier.size(23.dp), ink)
        Text(label, Modifier.weight(1f), color = ink, style = MaterialTheme.typography.bodyMedium,
            fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal)
    }
}

private fun Modifier.navFocusRing(tint: Color) = drawBehind {
    val inset = 1.dp.toPx()
    drawRoundRect(tint, Offset(inset, inset), Size((size.width - 2 * inset).coerceAtLeast(0f),
        (size.height - 2 * inset).coerceAtLeast(0f)), CornerRadius(11.dp.toPx()), style = Stroke(1.5.dp.toPx()))
}

private enum class HomeRoute(private val titleKey: String, private val detailKey: String, private val labelKey: String, private val actionKey: String, val icon: InteriorIcon) {
    DEVICES("ui_conexion_de_dispositivos_6a777d41", "ui_conecta_tus_equipos_por_118a1ade",
        "ui_lan_y_usb_c36646e4", "ui_ver_conexiones_6c2d8216", InteriorIcon.LAN),
    CLOUD("ui_nube_236ab8ed", "ui_explora_tus_respaldos_en_bd3bb499",
        "ui_google_drive_421c0ea0", "ui_abrir_nube_744f929e", InteriorIcon.NUBE),
    LIBRARY("ui_biblioteca_497ac5c1", "ui_consulta_tus_juegos_y_00dfb89d",
        "ui_juegos_y_partidas_24b38acc", "ui_abrir_biblioteca_13560a8e", InteriorIcon.BIBLIOTECA),
    COVERS("ui_caratulas_b5f86887", "home_covers_detail", "ui_caratulas_b5f86887", "ui_abrir_caratulas_3321b2d8", InteriorIcon.GALERIA),
    ACTIVITY("home_activity", "ui_envios_recibidos_e_historial_0661096d", "home_activity", "ui_abrir_bf763df7", InteriorIcon.TRANSFERENCIAS),
    SETTINGS("ui_ajustes_9751f876", "home_settings_detail", "ui_ajustes_9751f876", "ui_abrir_bf763df7", InteriorIcon.AJUSTES);

    val title: String get() = tr(titleKey)
    val detail: String get() = tr(detailKey)
    val label: String get() = tr(labelKey)
    val action: String get() = tr(actionKey)
}

@Composable
internal fun WorkspaceHome(desktop: Boolean, onLocal: () -> Unit, onCloud: () -> Unit, onSaves: () -> Unit, onTransfers: () -> Unit, onCovers: () -> Unit={}, onSettings: () -> Unit={}) {
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val columns = homeGridColumns(desktop, maxWidth.value.toInt())
        val cardWidth = (maxWidth - 12.dp * (columns - 1).toFloat()) / columns
        val tall = desktop && columns > 1
        val desktopHeight = (cardWidth * .85f).coerceIn(206.dp, 325.dp)
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = 16.dp),
            verticalArrangement = Arrangement.spacedBy(if (desktop) 14.dp else 12.dp)) {
            item(key="home-hero") { HomeHero() }
            HomeRoute.entries.chunked(columns).forEach { row ->
                item(key = row.first()) {
                    Row(Modifier.fillMaxWidth().then(if (tall) Modifier.height(IntrinsicSize.Min) else Modifier),
                        horizontalArrangement = Arrangement.spacedBy(if (desktop) 14.dp else 9.dp)) {
                        row.forEach { entry ->
                            val onOpen = when (entry) {
                                HomeRoute.DEVICES -> onLocal
                                HomeRoute.CLOUD -> onCloud
                                HomeRoute.LIBRARY -> onSaves
                                HomeRoute.COVERS -> onCovers
                                HomeRoute.ACTIVITY -> onTransfers
                                HomeRoute.SETTINGS -> onSettings
                            }
                            HomeRouteCard(entry, tall, desktopHeight,
                                Modifier.weight(1f).then(if (tall) Modifier.fillMaxHeight() else Modifier), onOpen)
                        }
                    }
                }
            }

        }
    }
}

@Composable
private fun HomeHero() {
    val colors=MaterialTheme.colorScheme
    GlassSurface(Modifier.fillMaxWidth(),containerColor=colors.primaryContainer,borderColor=colors.outlineVariant) {
        Row(Modifier.fillMaxWidth().padding(horizontal=18.dp,vertical=16.dp),verticalAlignment=Alignment.CenterVertically,
            horizontalArrangement=Arrangement.spacedBy(14.dp)) {
            Column(Modifier.weight(1f),verticalArrangement=Arrangement.spacedBy(4.dp)) {
                Text("CREAMCLOUD",style=MaterialTheme.typography.labelSmall,letterSpacing=1.sp,color=colors.onPrimaryContainer)
                Text(tr("home_hero_title"),style=MaterialTheme.typography.headlineSmall,fontWeight=FontWeight.Bold,color=colors.onPrimaryContainer)
                Text(tr("home_hero_detail"),style=MaterialTheme.typography.bodyMedium,color=colors.onPrimaryContainer)
            }
            InteriorGlyph(InteriorIcon.APP,Modifier.size(65.dp),colors.onPrimaryContainer)
        }
    }
}

@Composable
internal fun WorkspaceTransferShortcut(onClick: () -> Unit, modifier: Modifier = Modifier) {
    val colors = MaterialTheme.colorScheme
    val ink = workspaceReadableInk(colors.onSurface, colors.surface)
    Surface(onClick = workspaceSoundAction(WorkspaceCue.OPEN, onClick), modifier = modifier.fillMaxWidth(), shape = RoundedCornerShape(14.dp),
        color = colors.surface, contentColor = ink, border = BorderStroke(1.dp, colors.outlineVariant)) {
        Box {
            WorkspaceCornerPattern(WorkspaceMotif.TRANSFERS, colors.primary, Modifier.matchParentSize())
            Row(Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 9.dp),
                verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(9.dp)) {
                Box(Modifier.size(35.dp).clip(RoundedCornerShape(9.dp)).background(colors.secondaryContainer),
                    contentAlignment = Alignment.Center) {
                    InteriorGlyph(InteriorIcon.TRANSFERENCIAS, Modifier.size(22.dp),
                        workspaceReadableInk(colors.onSecondaryContainer, colors.secondaryContainer))
                }
                Column(Modifier.weight(1f)) {
                    Text(tr("ui_transferencias_89c62623"), style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold)
                    Text(tr("ui_envios_recibidos_e_historial_0661096d"), color = colors.onSurfaceVariant, style = MaterialTheme.typography.labelSmall)
                }
                Text("→", style = MaterialTheme.typography.titleMedium)
            }
        }
    }
}

@Composable
private fun HomeRouteCard(route: HomeRoute, tall: Boolean, desktopHeight: androidx.compose.ui.unit.Dp,
    modifier: Modifier, onOpen: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val aero = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    val ink = workspaceReadableInk(colors.onSurface, colors.surface)
    val shape = materialShape(RoundedCornerShape(18.dp))
    val input=remember { MutableInteractionSource() }
    val focused by input.collectIsFocusedAsState()
    val pad = if (tall) (desktopHeight * .058f).coerceIn(15.dp, 30.dp) else 12.dp
    Surface(onClick = workspaceSoundAction(WorkspaceCue.OPEN, onOpen), modifier = modifier.then(if (tall) Modifier.heightIn(min = desktopHeight) else Modifier.heightIn(min=125.dp))
            .directionalDepth(shape,colors.primary,LocalButtonStyle.current==ButtonStyle.RETRO)
            .workspacePressFeedback(input),
        shape = shape, color = colors.surface, shadowElevation = 0.dp, interactionSource=input,
        border = BorderStroke(if(focused) 2.dp else 1.dp, if(focused) colors.primary else colors.outlineVariant)) {
        Box {
            if (aero) Canvas(Modifier.matchParentSize()) {
                drawRect(Brush.verticalGradient(0f to Color.White.copy(alpha = .19f),
                    .52f to Color.Transparent, 1f to colors.primary.copy(alpha = .14f)))
                drawOval(Color.White.copy(alpha = .14f), Offset(-size.width * .13f, -size.height * .47f),
                    Size(size.width * 1.26f, size.height * .85f))
            }
            WorkspaceCornerPattern(
                when (route) {
                    HomeRoute.DEVICES -> WorkspaceMotif.LINK
                    HomeRoute.CLOUD -> WorkspaceMotif.CLOUD
                    HomeRoute.LIBRARY -> WorkspaceMotif.LIBRARY
                    HomeRoute.COVERS -> WorkspaceMotif.LIBRARY
                    HomeRoute.ACTIVITY -> WorkspaceMotif.TRANSFERS
                    HomeRoute.SETTINGS -> WorkspaceMotif.LINK
                },
                colors.primary, Modifier.matchParentSize()
            )
            Box(Modifier.matchParentSize().panelFooter(LocalDecoration.current.panel,colors.primary))
            Column(Modifier.fillMaxWidth().padding(pad), verticalArrangement = Arrangement.spacedBy(if (tall) 9.dp else 5.dp)) {
                if (tall) {
                    RouteTag(route, true)
                    HomeArt(route, ink, colors.surface, Modifier.fillMaxWidth().height(desktopHeight * .46f))
                    Box(Modifier.weight(1f)) { RouteCopy(route, true, desktopHeight) }
                } else Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                        RouteTag(route, false)
                        RouteCopy(route, false, desktopHeight)
                    }
                    HomeArt(route, ink, colors.surface, Modifier.fillMaxWidth(.29f).height(70.dp))
                }
                HorizontalDivider(color = colors.outlineVariant)
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically) {
                    Text(route.action, style = MaterialTheme.typography.labelSmall, fontWeight = FontWeight.Bold)
                    Text("→", style = MaterialTheme.typography.labelLarge)
                }
            }
        }
    }
}

@Composable
private fun RouteTag(route: HomeRoute, tall: Boolean) {
    val colors = MaterialTheme.colorScheme
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(if (tall) 39.dp else 28.dp).clip(RoundedCornerShape(9.dp))
            .background(colors.secondaryContainer), contentAlignment = Alignment.Center) {
            InteriorGlyph(route.icon, Modifier.size(if (tall) 23.dp else 21.dp), workspaceReadableInk(colors.onSecondaryContainer, colors.secondaryContainer))
        }
        Text(route.label, Modifier.clip(RoundedCornerShape(6.dp)).background(colors.surfaceContainerLow)
            .padding(horizontal = 6.dp, vertical = 3.dp), style = MaterialTheme.typography.labelSmall.copy(
            fontSize = 9.sp, letterSpacing = .35.sp), fontWeight = FontWeight.Bold)
    }
}

@Composable
private fun RouteCopy(route: HomeRoute, tall: Boolean, desktopHeight: androidx.compose.ui.unit.Dp) {
    val titleSp = if (tall) (desktopHeight.value * .072f).coerceIn(18f, 26f).sp else 16.sp
    val detailSp = if (tall) (desktopHeight.value * .031f).coerceIn(12f, 16f).sp else 12.sp
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        Text(route.title, style = MaterialTheme.typography.titleLarge.copy(fontSize = titleSp, lineHeight = titleSp * 1.16f),
            fontWeight = FontWeight.Bold)
        Text(route.detail, color = MaterialTheme.colorScheme.onSurfaceVariant,
            style = MaterialTheme.typography.bodySmall.copy(fontSize = detailSp, lineHeight = detailSp * 1.38f))
    }
}

// Artwork translated from the authored 208 × 90 vector illustrations in the interactive prototype.
@Composable
private fun HomeArt(route: HomeRoute, ink: Color, paper: Color, modifier: Modifier) {
    if(route==HomeRoute.COVERS || route==HomeRoute.ACTIVITY || route==HomeRoute.SETTINGS) {
        Box(modifier,contentAlignment=Alignment.Center) { InteriorGlyph(route.icon,Modifier.fillMaxHeight(.78f).aspectRatio(1f),ink) }
        return
    }
    val paths = remember(route) {
        val data = when (route) {
            HomeRoute.DEVICES -> listOf("M60 45h35m27 0h35M108 57v15", "M44 58v9m-10 0h20",
                "M103 42h11m-9 6h7", "M164 58h10")
            HomeRoute.CLOUD -> listOf("M33 62h147m-133 9h119", "M64 59a14 14 0 0 1 0-28 23 23 0 0 1 43-7 16 16 0 1 1 17 35z",
                "M93 32v15m-6-9 6-6 6 6", "M131 61h19m-11-4-4 8m8-8 4 8")
            HomeRoute.LIBRARY -> listOf("M36 75h134", "M87 58h35m-29 6h11m-7-27v12m-6-6h12m10-4h.1m5 7h.1")
            else -> emptyList()
        }
        data.map { PathParser().parsePathString(it).toPath() }
    }
    Canvas(modifier) {
        val ratio = minOf(size.width / 208f, size.height / 90f)
        withTransform({
            translate((size.width - 208f * ratio) / 2, (size.height - 90f * ratio) / 2)
            scale(ratio, ratio, Offset.Zero)
        }) {
            val stroke = Stroke(2f, cap = StrokeCap.Round, join = StrokeJoin.Round)
            fun plate(x: Float, y: Float, w: Float, h: Float, r: Float, light: Boolean) {
                val top = Offset(x, y)
                val box = Size(w, h)
                drawRoundRect(if (light) paper else ink, top, box, CornerRadius(r))
                drawRoundRect(ink, top, box, CornerRadius(r), style = stroke)
            }
            when (route) {
                HomeRoute.DEVICES -> {
                    drawPath(paths[0], ink, style = Stroke(2f, cap = StrokeCap.Round,
                        pathEffect = PathEffect.dashPathEffect(floatArrayOf(3f, 6f))))
                    plate(24f, 26f, 39f, 32f, 5f, true)
                    drawPath(paths[1], ink, style = stroke)
                    plate(96f, 32f, 25f, 26f, 7f, false)
                    drawPath(paths[2], paper, style = stroke)
                    plate(157f, 21f, 24f, 45f, 6f, true)
                    drawPath(paths[3], ink, style = stroke)
                    drawCircle(ink, 4f, Offset(108f, 75f))
                }
                HomeRoute.CLOUD -> {
                    drawPath(paths[0], ink.copy(alpha = .33f), style = stroke)
                    drawPath(paths[1], paper)
                    drawPath(paths[1], ink, style = stroke)
                    drawPath(paths[2], ink, style = stroke)
                    plate(122f, 49f, 37f, 25f, 6f, false)
                    drawPath(paths[3], paper, style = stroke)
                }
                HomeRoute.LIBRARY -> {
                    drawPath(paths[0], ink.copy(alpha = .37f), style = stroke)
                    rotate(-12f, Offset(64f, 49f)) { plate(50f, 29f, 29f, 41f, 5f, true) }
                    rotate(12f, Offset(141f, 49f)) { plate(128f, 28f, 27f, 42f, 5f, true) }
                    plate(79f, 16f, 51f, 57f, 8f, false)
                    drawPath(paths[1], paper, style = stroke)
                }
                else -> Unit
            }
        }
    }
}
