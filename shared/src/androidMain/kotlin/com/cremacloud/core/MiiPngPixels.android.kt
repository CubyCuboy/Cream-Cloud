package com.cremacloud.core

import android.graphics.Bitmap
import android.graphics.BitmapFactory

internal actual fun decodeMiiPngPixels(bytes: ByteArray, width: Int, height: Int): IntArray? {
    val options = BitmapFactory.Options().apply {
        inPreferredConfig = Bitmap.Config.ARGB_8888
        inPremultiplied = false
    }
    val bitmap = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, options) ?: return null
    return try {
        if (bitmap.width != width || bitmap.height != height) return null
        IntArray(width * height).also { bitmap.getPixels(it, 0, width, 0, 0, width, height) }
    } finally {
        bitmap.recycle()
    }
}
