package com.cremacloud.core

import java.io.ByteArrayInputStream
import javax.imageio.ImageIO
import javax.imageio.stream.MemoryCacheImageInputStream

internal actual fun decodeMiiPngPixels(bytes: ByteArray, width: Int, height: Int): IntArray? {
    val stream = MemoryCacheImageInputStream(ByteArrayInputStream(bytes))
    val reader = ImageIO.getImageReadersByFormatName("png").next()
    return stream.use {
        try {
            reader.setInput(it, true, true)
            if (reader.getWidth(0) != width || reader.getHeight(0) != height) return null
            reader.read(0).getRGB(0, 0, width, height, null, 0, width)
        } finally {
            reader.dispose()
        }
    }
}
