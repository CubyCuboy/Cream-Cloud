package com.cremacloud.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.tr
import com.cremacloud.testtransfer.WiiUConversionChoice
import com.cremacloud.testtransfer.WiiUConversionPrompt

@Composable
internal fun WiiUVideoConversionDialog(prompt: WiiUConversionPrompt, onChoice: (WiiUConversionChoice) -> Unit) {
    AlertDialog(
        onDismissRequest = { onChoice(WiiUConversionChoice.CANCEL) },
        title = { Text(tr("wiiu_video_copy_title")) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(prompt.filename)
                if (prompt.converting) {
                    Text(tr("wiiu_video_converting"))
                    val progress = prompt.progress
                    if (progress == null) LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                    else {
                        LinearProgressIndicator(progress = { progress }, modifier = Modifier.fillMaxWidth())
                        Text(tr("wiiu_video_percent", (progress * 100).toInt()))
                    }
                } else {
                    Text(tr("wiiu_video_copy_description"))
                    if (!prompt.available) Text(tr("wiiu_video_unavailable"))
                }
            }
        },
        confirmButton = {
            if (!prompt.converting) TextButton(
                enabled = prompt.available,
                onClick = { onChoice(WiiUConversionChoice.COMPATIBLE) }
            ) { Text(tr("wiiu_video_send_copy")) }
        },
        dismissButton = {
            if (!prompt.converting) TextButton(onClick = { onChoice(WiiUConversionChoice.ORIGINAL) }) {
                Text(tr("wiiu_video_send_original"))
            }
            TextButton(onClick = { onChoice(WiiUConversionChoice.CANCEL) }) {
                Text(tr("ui_cancelar_c111e0ab"))
            }
        }
    )
}
