package com.cremacloud.ui

import com.cremacloud.core.tr
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp

/**
 * Previews Android de los temas (duplicados en androidMain para poder
 * renderizarlos con el tooling de Android Studio).
 */

@Composable
private fun AndroidThemeSampleContent() {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(MaterialTheme.colorScheme.background)
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.fillMaxWidth()
        ) {
            Box(
                modifier = Modifier
                    .size(40.dp)
                    .clip(RoundedCornerShape(12.dp))
                    .background(MaterialTheme.colorScheme.primary),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = "Aa",
                    color = MaterialTheme.colorScheme.onPrimary,
                    fontWeight = FontWeight.Bold
                )
            }
            Spacer(Modifier.width(12.dp))
            Column {
                Text(
                    text = tr("android_app_brand"),
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = tr("android_preview_device_connected"),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }

        GlassSurface(
            shape = RoundedCornerShape(20.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(Modifier.padding(16.dp)) {
                Text(text = tr("android_preview_sample_card"), style = MaterialTheme.typography.titleMedium)
                Spacer(Modifier.height(6.dp))
                Text(
                    text = tr("android_preview_surface_description"),
                    style = MaterialTheme.typography.bodyMedium
                )
                Spacer(Modifier.height(10.dp))
                Button(onClick = {}, modifier = Modifier.fillMaxWidth()) {
                    Text(tr("android_preview_primary_button"))
                }
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilterChip(selected = true, onClick = {}, label = { Text(tr("android_preview_active")) })
            FilterChip(selected = false, onClick = {}, label = { Text(tr("android_preview_inactive")) })
        }

        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.secondaryContainer,
            modifier = Modifier.fillMaxWidth()
        ) {
            Row(
                modifier = Modifier.padding(14.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Box(
                    modifier = Modifier
                        .size(32.dp)
                        .clip(RoundedCornerShape(10.dp))
                        .background(MaterialTheme.colorScheme.secondary)
                )
                Spacer(Modifier.width(12.dp))
                Text(
                    text = tr("android_preview_secondary_item"),
                    color = MaterialTheme.colorScheme.onSecondaryContainer
                )
            }
        }
    }
}

@Preview(name = "Wii U clásico (Android)", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUClasicoAndroid() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_CLASICO) { AndroidThemeSampleContent() }
}

@Preview(name = "Wii U pastel (Android)", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUPastelAndroid() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_PASTEL) { AndroidThemeSampleContent() }
}

@Preview(name = "Wii U neón (Android)", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUNeonAndroid() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_NEON) { AndroidThemeSampleContent() }
}

@Preview(name = "Wii U verde (Android)", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUVerdeAndroid() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_VERDE) { AndroidThemeSampleContent() }
}

@Preview(name = "Wii U café (Android)", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUCafeAndroid() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_CAFE) { AndroidThemeSampleContent() }
}

@Preview(name = "Botones Frutiger Aero (Android)", widthDp = 540, heightDp = 720, showBackground = true)
@Composable
fun PreviewFrutigerButtonsAndroid() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_CLASICO) {
        CompositionLocalProvider(LocalButtonStyle provides ButtonStyle.FRUTIGER) {
            Column(
                modifier = Modifier.fillMaxSize().background(MaterialTheme.colorScheme.background).padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Button(onClick = {}, modifier = Modifier.fillMaxWidth()) { Text(tr("android_preview_filled_glass")) }
                OutlinedButton(onClick = {}, modifier = Modifier.fillMaxWidth()) { Text(tr("android_preview_outlined_glass")) }
                TextButton(onClick = {}, modifier = Modifier.fillMaxWidth()) { Text(tr("android_preview_text_glass")) }
            }
        }
    }
}
