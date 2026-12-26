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
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp

/**
 * Contenido de ejemplo usado en los previews para mostrar cómo se ve
 * cada tema aplicado a una pantalla real.
 */
@Composable
private fun ThemeSampleContent() {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(MaterialTheme.colorScheme.background)
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        // Encabezado simulado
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
                    text = tr("ui_aa_2c419ecc"),
                    color = MaterialTheme.colorScheme.onPrimary,
                    fontWeight = FontWeight.Bold
                )
            }
            Spacer(Modifier.width(12.dp))
            Column {
                Text(
                    text = tr("ui_crema_cloud_997d158e"),
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = tr("ui_samsung_conectado_8ef2f9ce"),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }

        // Tarjeta con botón principal
        GlassSurface(
            shape = RoundedCornerShape(20.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            Column(Modifier.padding(16.dp)) {
                Text(
                    text = tr("ui_tarjeta_de_ejemplo_11c7e041"),
                    style = MaterialTheme.typography.titleMedium
                )
                Spacer(Modifier.height(6.dp))
                Text(
                    text = tr("ui_asi_se_ven_las_39ebb6b9"),
                    style = MaterialTheme.typography.bodyMedium
                )
                Spacer(Modifier.height(10.dp))
                Button(
                    onClick = {},
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(tr("ui_boton_principal_a9887857"))
                }
            }
        }

        // Chips
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilterChip(selected = true, onClick = {}, label = { Text(tr("ui_activo_10140fb9")) })
            FilterChip(selected = false, onClick = {}, label = { Text(tr("ui_inactivo_2ed81781")) })
        }

        // Elemento secundario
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
                    text = tr("ui_elemento_secundario_98833eb1"),
                    color = MaterialTheme.colorScheme.onSecondaryContainer
                )
            }
        }
    }
}

@Preview(name = "Wii U clásico", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUClasico() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_CLASICO, appearanceMode = AppearanceMode.LIGHT) {
        ThemeSampleContent()
    }
}

@Preview(name = "Wii U pastel", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUPastel() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_PASTEL, appearanceMode = AppearanceMode.LIGHT) {
        ThemeSampleContent()
    }
}

@Preview(name = "Wii U neón", widthDp = 360, heightDp = 720, showBackground = true)
@Composable
fun PreviewWiiUNeon() {
    CremaAppTheme(theme = CremaAppTheme.WIIU_NEON, appearanceMode = AppearanceMode.DARK) {
        ThemeSampleContent()
    }
}


