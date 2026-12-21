package com.cremacloud.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * Pantalla de Ajustes: selección de tema y estilo de botones,
 * ambos con cambio en caliente y persistidos.
 */
internal val CREAM_CLOUD_VERSION: String
    get() = com.cremacloud.updates.runningAppVersion() ?: "Sin determinar"

@Composable
fun SettingsScreen(
    viewModel: CremaCloudViewModel,
    launcherIconSettings: (@Composable () -> Unit)? = null
) {
    val currentTheme by viewModel.currentTheme.collectAsState()
    val currentButtonStyle by viewModel.buttonStyle.collectAsState()

    BoxWithConstraints(Modifier.fillMaxSize()) {
        val wide = maxWidth >= 840.dp
        Column(
            modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState())
                .padding(horizontal = 4.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            Text("Cream Cloud · $CREAM_CLOUD_VERSION", style = MaterialTheme.typography.labelLarge)
            launcherIconSettings?.invoke()
            SettingsCard("Estilo de botones") {
                ButtonStyle.entries.forEach { style ->
                    StyleOptionCard(
                        style = style,
                        selected = style == currentButtonStyle,
                        onClick = { viewModel.setButtonStyle(style) }
                    )
                }
            }
            SettingsCard("Tema de color") {
                if (wide) {
                    CremaAppTheme.entries.chunked(2).forEach { row ->
                        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                            row.forEach { theme ->
                                Box(Modifier.weight(1f)) {
                                    ThemeOptionCard(
                                        theme = theme,
                                        selected = theme == currentTheme,
                                        onClick = { viewModel.setTheme(theme) }
                                    )
                                }
                            }
                            if (row.size == 1) Spacer(Modifier.weight(1f))
                        }
                    }
                } else {
                    CremaAppTheme.entries.forEach { theme ->
                        ThemeOptionCard(
                            theme = theme,
                            selected = theme == currentTheme,
                            onClick = { viewModel.setTheme(theme) }
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun ThemeOptionCard(
    theme: CremaAppTheme,
    selected: Boolean,
    onClick: () -> Unit
) {
    val scheme = theme.colorScheme()
    val shape = RoundedCornerShape(20.dp)

    GlassSurface(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .clickable(onClick = onClick),
        shape = shape,
        containerColor = if (selected) {
            scheme.primaryContainer.copy(alpha = 0.55f)
        } else {
            MaterialTheme.colorScheme.surface.copy(alpha = 0.55f)
        },
        borderColor = if (selected) scheme.primary else MaterialTheme.colorScheme.outlineVariant
    ) {
        Row(
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 14.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ThemeSwatch(color = scheme.primary)
                ThemeSwatch(color = scheme.secondary)
                ThemeSwatch(color = scheme.tertiary)
                ThemeSwatch(color = scheme.background)
            }

            Spacer(Modifier.width(14.dp))

            Column(Modifier.weight(1f)) {
                Text(
                    text = theme.displayName,
                    style = MaterialTheme.typography.bodyLarge,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = theme.modeLabel,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            SelectionIndicator(selected = selected, color = scheme.primary)
        }
    }
}

@Composable
private fun StyleOptionCard(
    style: ButtonStyle,
    selected: Boolean,
    onClick: () -> Unit
) {
    val shape = RoundedCornerShape(20.dp)
    val primary = MaterialTheme.colorScheme.primary

    GlassSurface(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .clickable(onClick = onClick),
        shape = shape,
        containerColor = if (selected) {
            primary.copy(alpha = 0.18f)
        } else {
            MaterialTheme.colorScheme.surface.copy(alpha = 0.55f)
        },
        borderColor = if (selected) primary else MaterialTheme.colorScheme.outlineVariant
    ) {
        Column(Modifier.padding(14.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(
                        text = style.displayName,
                        style = MaterialTheme.typography.bodyLarge,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(
                        text = when (style) {
                            ButtonStyle.SOLIDO -> "Relleno, opaco y plano."
                            ButtonStyle.FRUTIGER -> "Glass: transparencias, brillos y sombras."
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                SelectionIndicator(selected = selected, color = primary)
            }

            Spacer(Modifier.height(12.dp))

            CompositionLocalProvider(LocalButtonStyle provides style) {
                Button(onClick = {}, modifier = Modifier.fillMaxWidth()) {
                    Text("Vista previa")
                }
            }
        }
    }
}

@Composable
private fun SelectionIndicator(selected: Boolean, color: Color) {
    if (selected) {
        Box(
            modifier = Modifier
                .size(26.dp)
                .clip(RoundedCornerShape(13.dp))
                .background(color),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = "✓",
                color = Color.White,
                fontSize = 14.sp,
                fontWeight = FontWeight.Bold
            )
        }
    } else {
        Box(
            modifier = Modifier
                .size(26.dp)
                .clip(RoundedCornerShape(13.dp))
                .background(MaterialTheme.colorScheme.surfaceVariant)
        )
    }
}

@Composable
private fun ThemeSwatch(color: Color) {
    Box(
        modifier = Modifier
            .padding(end = 6.dp)
            .size(30.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(color)
    )
}
