package com.cremacloud.ui

import com.cremacloud.core.tr

import com.cremacloud.core.WorkspaceCue

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cremacloud.workspaceReadableInk

/** A single masthead in the visual language of the collection cards. */
@Composable
internal fun WorkspaceSectionHeader(
    title: String, subtitle: String, icon: InteriorIcon, modifier: Modifier = Modifier,
    onBack: (() -> Unit)? = null, actionIcon: InteriorIcon? = null, actionLabel: String = "",
    onAction: (() -> Unit)? = null
) {
    val colors = MaterialTheme.colorScheme
    val ink = workspaceReadableInk(colors.onPrimaryContainer, colors.primaryContainer)
    val shape = RoundedCornerShape(17.dp)
    Surface(modifier.fillMaxWidth(), shape = shape, color = colors.primaryContainer, contentColor = ink,
        border = BorderStroke(1.dp, colors.outlineVariant)) {
        val glass = if (LocalButtonStyle.current == ButtonStyle.FRUTIGER) Modifier.background(
            Brush.verticalGradient(listOf(Color.White.copy(alpha = .17f), Color.Transparent))) else Modifier
        Row(Modifier.fillMaxWidth().then(glass).padding(horizontal = 8.dp, vertical = 9.dp),
            horizontalArrangement = Arrangement.spacedBy(7.dp), verticalAlignment = Alignment.CenterVertically) {
            if (onBack != null) IconButton(onClick = onBack, cue = WorkspaceCue.BACK, modifier = Modifier.size(42.dp)
                .semantics { contentDescription = tr("ui_volver_84a715a7") }) {
                InteriorGlyph(InteriorIcon.ATRAS, Modifier.size(19.dp), ink)
            }
            Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(ink.copy(alpha = .10f)),
                contentAlignment = Alignment.Center) { InteriorGlyph(icon, Modifier.size(24.dp), ink) }
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                if (subtitle.isNotBlank()) Text(subtitle, style = MaterialTheme.typography.bodySmall)
            }
            if (actionIcon != null && onAction != null) IconButton(onClick = onAction,
                modifier = Modifier.size(44.dp).semantics { contentDescription = actionLabel }) {
                InteriorGlyph(actionIcon, Modifier.size(23.dp), ink)
            }
        }
    }
}

@Composable
internal fun CollectionTabs(labels: List<Pair<String, InteriorIcon>>, selected: Int, counts: List<Int>? = null, animatedSelection: Boolean = false, onSelect: (Int) -> Unit) {
    val scheme = MaterialTheme.colorScheme
    Surface(Modifier.fillMaxWidth(), color = scheme.surfaceContainerLow,
        shape = RoundedCornerShape(14.dp), border = BorderStroke(1.dp, scheme.outlineVariant)) {
        Row(Modifier.fillMaxWidth().padding(4.dp).selectableGroup(), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            labels.forEachIndexed { index, (title, icon) ->
                val active = index == selected
                val targetFill = if (active) scheme.secondaryContainer else scheme.surfaceContainerLow
                val fill = if (animatedSelection) {
                    animateColorAsState(targetFill, tween(170), label = tr("ui_pestana_de_biblioteca_cc567ab4")).value
                } else targetFill
                val ink = workspaceReadableInk(if (active) scheme.onSecondaryContainer else scheme.onSurface, fill)
                val tile = Modifier.weight(1f).heightIn(min = 45.dp).clip(RoundedCornerShape(10.dp)).background(fill)
                    .selectable(active, role = Role.Tab, onClick = workspaceSoundAction(if (active) null else WorkspaceCue.TAB) { onSelect(index) }).padding(horizontal = 4.dp, vertical = 6.dp)
                val count = counts?.getOrNull(index)
                if (count == null) {
                    val underline = if (animatedSelection) animateDpAsState(
                        if (active) 20.dp else 0.dp, tween(175), label = tr("ui_indicador_de_pestana_11d36559")
                    ).value else 0.dp
                    Box(tile, contentAlignment = Alignment.Center) {
                    Row(Modifier, horizontalArrangement = Arrangement.spacedBy(4.dp, Alignment.CenterHorizontally),
                        verticalAlignment = Alignment.CenterVertically) {
                        InteriorGlyph(icon, Modifier.size(16.dp), ink)
                        Text(title, color = ink, style = MaterialTheme.typography.labelMedium, maxLines = 2,
                            overflow = TextOverflow.Ellipsis, fontWeight = if (active) FontWeight.Bold else FontWeight.Medium)
                    }
                    if (underline > 0.dp) Box(
                        Modifier.align(Alignment.BottomCenter).offset(y = 4.dp)
                            .width(underline).height(2.dp)
                            .background(scheme.primary, RoundedCornerShape(2.dp))
                    )
                    }
                } else Column(tile, horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(3.dp, Alignment.CenterVertically)) {
                    val badgeFill = if (active) scheme.primary else scheme.secondaryContainer
                    Surface(shape = RoundedCornerShape(12.dp), color = badgeFill,
                        contentColor = workspaceReadableInk(if (active) scheme.onPrimary else scheme.onSecondaryContainer, badgeFill),
                        modifier = Modifier.semantics { contentDescription = tr("ui_elementos_672575b5", count) }) {
                        Box(Modifier.widthIn(min = 26.dp).padding(horizontal = 5.dp, vertical = 1.dp), contentAlignment = Alignment.Center) {
                            Text(if (count > 999) "999+" else count.toString(), style = MaterialTheme.typography.labelSmall,
                                fontWeight = FontWeight.Bold)
                        }
                    }
                    Text(title, color = ink, style = MaterialTheme.typography.labelMedium, maxLines = 2,
                        overflow = TextOverflow.Ellipsis, fontWeight = if (active) FontWeight.Bold else FontWeight.Medium)
                }
            }
        }
    }
}

@Composable
internal fun CollectionLabel(text: String, modifier: Modifier = Modifier) {
    val colors = MaterialTheme.colorScheme
    Surface(modifier, shape = RoundedCornerShape(6.dp), color = colors.secondaryContainer,
        contentColor = workspaceReadableInk(colors.onSecondaryContainer, colors.secondaryContainer)) {
        Text(text, Modifier.padding(horizontal = 6.dp, vertical = 3.dp), style = MaterialTheme.typography.labelSmall,
            maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** Common footer for file, save and account cards. Destructive actions remain distinct. */
@Composable
internal fun TransferRecordActions(primaryLabel: String = tr("ui_abrir_bf763df7"), onPrimary: (() -> Unit)? = null,
    onHide: (() -> Unit)? = null, onDelete: (() -> Unit)? = null) {
    if (onPrimary == null && onHide == null && onDelete == null) return
    val colors = MaterialTheme.colorScheme
    var expanded by remember { mutableStateOf(false) }
    androidx.compose.material3.HorizontalDivider(color = colors.outlineVariant.copy(alpha = .65f))
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalAlignment = Alignment.CenterVertically) {
        if (onPrimary != null) OutlinedButton(onClick = onPrimary) { Text(primaryLabel) }
        Spacer(Modifier.weight(1f))
        if (onHide != null || onDelete != null) Box {
            IconButton(onClick = { expanded = true }, modifier = Modifier.semantics { contentDescription = tr("ui_mas_acciones_db64040d") }) {
                Text("⋯", color = colors.onSurface, style = MaterialTheme.typography.titleLarge)
            }
            DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
                if (onHide != null) DropdownMenuItem(text = { Text(tr("ui_quitar_del_historial_f67d6720")) },
                    onClick = { expanded = false; onHide() })
                if (onDelete != null) DropdownMenuItem(text = { Text(tr("ui_eliminar_copia_local_e82a7b24"), color = colors.error) },
                    onClick = { expanded = false; onDelete() })
            }
        }
    }
}

internal enum class TransferFilter(private val labelKey: String, val icon: InteriorIcon?) {
    ALL("ui_todo_fdebf667", null), MEDIA("ui_multimedia_82dabd0b", InteriorIcon.GALERIA),
    SAVES("ui_partidas_64f94394", InteriorIcon.PARTIDAS), ACCOUNTS("ui_cuentas_dbda7d8b", InteriorIcon.CUENTA);

    val label: String get() = tr(labelKey)
}

internal fun transferCategory(storageCategory: String?, account: Boolean = false): TransferFilter? =
    if (account) TransferFilter.ACCOUNTS else when (storageCategory?.trim()?.lowercase()) {
        "multimedia" -> TransferFilter.MEDIA
        "saves", "partidas" -> TransferFilter.SAVES
        "accounts", "cuentas" -> TransferFilter.ACCOUNTS
        else -> null
    }
