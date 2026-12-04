package com.cremacloud.ui

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cremacloud.core.GameTitle

internal enum class NotchConnectionState { IDLE, WAITING, CONNECTED, LOST, CLOUD }

internal data class NotchConnection(
    val title: String,
    val detail: String,
    val state: NotchConnectionState
)

internal data class NotchPage(val title: String, val subtitle: String)

@Composable
internal fun AppNotch(
    page: NotchPage,
    backButton: (@Composable () -> Unit)?,
    connection: NotchConnection,
    localDownload: String?,
    driveDownload: String?,
    coverDownloadCount: Int,
    activeCoverTitles: List<GameTitle>,
    pendingLocalFiles: Int,
    retrying: Boolean,
    onOpenConnection: () -> Unit,
    onResumeConnection: (() -> Unit)?,
    onFinishConnection: (() -> Unit)?,
    onOpenFiles: () -> Unit,
    onOpenDrive: () -> Unit,
    onOpenCovers: () -> Unit,
    onOpenCover: (GameTitle) -> Unit
) {
    val scheme = MaterialTheme.colorScheme
    val (background, foreground) = when (connection.state) {
        NotchConnectionState.CONNECTED -> scheme.tertiaryContainer to scheme.onTertiaryContainer
        NotchConnectionState.LOST -> scheme.errorContainer to scheme.onErrorContainer
        NotchConnectionState.WAITING -> scheme.secondaryContainer to scheme.onSecondaryContainer
        NotchConnectionState.CLOUD -> scheme.primaryContainer to scheme.onPrimaryContainer
        NotchConnectionState.IDLE -> scheme.primaryContainer to scheme.onPrimaryContainer
    }
    val container by animateColorAsState(background, tween(250), label = "notchContainer")
    val ink by animateColorAsState(foreground, tween(250), label = "notchContent")
    val shape = RoundedCornerShape(24.dp)
    val fileDownloadCount = listOfNotNull(localDownload, driveDownload).size
    val total = coverDownloadCount + fileDownloadCount
    var expanded by remember { mutableStateOf(false) }

    GlassSurface(
        modifier = Modifier.fillMaxWidth(),
        shape = shape,
        containerColor = container,
        borderColor = scheme.outlineVariant,
        effectTint = scheme.primary
    ) {
        CompositionLocalProvider(LocalContentColor provides ink) {
            Column {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 4.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    backButton?.invoke()
                    AnimatedContent(
                        targetState = page,
                        modifier = Modifier.weight(1f).padding(start = if (backButton == null) 12.dp else 2.dp),
                        label = "notchPage"
                    ) { current ->
                        Column(Modifier.padding(vertical = 6.dp)) {
                            Text(
                                current.title,
                                style = MaterialTheme.typography.titleMedium,
                                fontWeight = FontWeight.SemiBold,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                            Text(
                                current.subtitle,
                                style = MaterialTheme.typography.bodySmall,
                                maxLines = 2,
                                overflow = TextOverflow.Ellipsis
                            )
                        }
                    }
                    Box {
                        IconButton(
                            onClick = { expanded = true },
                            modifier = Modifier.semantics { contentDescription = "Actividad, $total descargas en curso" }
                        ) {
                            AnimatedContent(total, label = "notchDownloads") { count ->
                                if (count > 0) {
                                    Surface(shape = CircleShape, color = scheme.primary, contentColor = scheme.onPrimary) {
                                        Text(
                                            if (count > 99) "99+" else count.toString(),
                                            modifier = Modifier.padding(horizontal = 6.dp, vertical = 2.dp),
                                            style = MaterialTheme.typography.labelMedium
                                        )
                                    }
                                } else {
                                    Canvas(Modifier.size(22.dp)) {
                                        for (position in listOf(0.25f, 0.5f, 0.75f)) {
                                            drawCircle(ink, size.width * 0.075f, Offset(size.width * position, size.height / 2))
                                        }
                                    }
                                }
                            }
                        }

                        DropdownMenu(
                            expanded = expanded,
                            onDismissRequest = { expanded = false },
                            modifier = Modifier.widthIn(min = 220.dp, max = 300.dp)
                        ) {
                            Text(
                                "Descargas · $total",
                                modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                                style = MaterialTheme.typography.titleSmall
                            )
                            DropdownMenuItem(
                                text = {
                                    Column {
                                        Text("Archivos locales · ${if (localDownload == null) 0 else 1}")
                                        val detail = localDownload ?: pendingLocalFiles.takeIf { it > 0 }?.let { "$it pendientes de recibir" }
                                        if (detail != null) Text(detail, style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    }
                                },
                                onClick = {
                                    expanded = false
                                    onOpenFiles()
                                }
                            )
                            if (driveDownload != null) {
                                DropdownMenuItem(
                                    text = {
                                        Column {
                                            Text("Google Drive · 1")
                                            Text(driveDownload, style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                        }
                                    },
                                    onClick = {
                                        expanded = false
                                        onOpenDrive()
                                    }
                                )
                            }
                            DropdownMenuItem(
                                text = { Text("Carátulas · $coverDownloadCount") },
                                onClick = {
                                    expanded = false
                                    onOpenCovers()
                                }
                            )
                            activeCoverTitles.take(3).forEach { title ->
                                DropdownMenuItem(
                                    text = {
                                        Text(
                                            title.name,
                                            modifier = Modifier.padding(start = 12.dp),
                                            style = MaterialTheme.typography.bodySmall,
                                            maxLines = 2,
                                            overflow = TextOverflow.Ellipsis
                                        )
                                    },
                                    onClick = {
                                        expanded = false
                                        onOpenCover(title)
                                    }
                                )
                            }
                            HorizontalDivider()
                            DropdownMenuItem(
                                text = {
                                    Column {
                                        Text(connection.title)
                                        if (connection.detail.isNotBlank()) Text(connection.detail, style = MaterialTheme.typography.bodySmall)
                                    }
                                },
                                onClick = {
                                    expanded = false
                                    onOpenConnection()
                                }
                            )
                            if (onResumeConnection != null) {
                                DropdownMenuItem(
                                    text = { Text(if (retrying) "Reconectando…" else "Retomar conexión") },
                                    enabled = !retrying,
                                    onClick = {
                                        expanded = false
                                        onResumeConnection()
                                    }
                                )
                            }
                            if (onFinishConnection != null) {
                                DropdownMenuItem(
                                    text = { Text("Finalizar conexión", color = scheme.error) },
                                    onClick = {
                                        expanded = false
                                        onFinishConnection()
                                    }
                                )
                            }
                        }
                    }
                }
                HorizontalDivider(color = ink.copy(alpha = 0.14f), modifier = Modifier.padding(horizontal = 12.dp))
                Row(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 4.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Row(
                        modifier = Modifier.weight(1f)
                            .clip(shape)
                            .combinedClickable(
                                role = Role.Button,
                                onClickLabel = if (connection.state == NotchConnectionState.IDLE) "Elegir conexión" else "Abrir conexión",
                                onClick = onOpenConnection,
                                onLongClickLabel = "Finalizar conexión",
                                onLongClick = onFinishConnection
                            )
                            .heightIn(min = 48.dp)
                            .padding(horizontal = 10.dp, vertical = 4.dp),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        val signal = when (connection.state) {
                            NotchConnectionState.LOST -> scheme.error
                            NotchConnectionState.CONNECTED -> scheme.tertiary
                            else -> ink
                        }
                        Canvas(Modifier.size(9.dp)) { drawCircle(signal) }
                        AnimatedContent(connection, label = "notchConnection") { current ->
                            Column {
                                Text(
                                    current.title,
                                    style = MaterialTheme.typography.labelLarge,
                                    fontWeight = FontWeight.SemiBold,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis
                                )
                                if (current.detail.isNotBlank()) {
                                    Text(
                                        current.detail,
                                        style = MaterialTheme.typography.labelSmall,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                            }
                        }
                    }

                    if (onResumeConnection != null) {
                        IconButton(
                            onClick = onResumeConnection,
                            enabled = !retrying,
                            modifier = Modifier.semantics {
                                contentDescription = if (retrying) "Reconectando" else "Retomar conexión"
                            }
                        ) {
                            Text("↻", style = MaterialTheme.typography.titleLarge)
                        }
                    }
                }
                AnimatedVisibility(
                    visible = total > 0 || retrying,
                    enter = expandVertically() + fadeIn(),
                    exit = shrinkVertically() + fadeOut()
                ) {
                    LinearProgressIndicator(
                        modifier = Modifier.fillMaxWidth().height(3.dp),
                        color = if (retrying) scheme.error else scheme.primary,
                        trackColor = container
                    )
                }
            }
        }
    }
}
