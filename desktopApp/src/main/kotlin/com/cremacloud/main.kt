package com.cremacloud

import androidx.compose.runtime.remember
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.graphics.toComposeImageBitmap
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application
import androidx.compose.ui.window.rememberWindowState

import org.jetbrains.skia.Image

fun main() = application {
    val icon = remember {
        object {}.javaClass.getResourceAsStream("/cream-cloud.png")?.use { stream ->
            BitmapPainter(Image.makeFromEncoded(stream.readBytes()).toComposeImageBitmap())
        }
    }
    Window(
        onCloseRequest = ::exitApplication,
        title = "Cream Cloud",
        icon = icon,
        state = rememberWindowState(width = 1040.dp, height = 740.dp)
    ) {
        App()
    }
}
