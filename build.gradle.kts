import java.awt.RenderingHints
import java.awt.image.BufferedImage
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import javax.imageio.ImageIO

plugins {
    alias(libs.plugins.androidApplication) apply false
    alias(libs.plugins.androidMultiplatformLibrary) apply false
    alias(libs.plugins.composeMultiplatform) apply false
    alias(libs.plugins.composeCompiler) apply false
    alias(libs.plugins.kotlinJvm) apply false
    alias(libs.plugins.kotlinMultiplatform) apply false
}

abstract class GenerateCreamCloudIcons : DefaultTask() {
    @get:InputFiles
    @get:PathSensitive(PathSensitivity.NAME_ONLY)
    abstract val sourceIcons: ConfigurableFileCollection

    @get:OutputDirectory
    abstract val outputDirectory: DirectoryProperty

    @TaskAction
    fun generate() {
        val directory = outputDirectory.get().asFile
        val sources = sourceIcons.files.associateBy(File::getName)
        val fallbackAliases = mutableListOf<String>()
        val colors = mapOf(
            "azul" to "blue", "cafe" to "coffee", "amarillo" to "yellow",
            "verde" to "green", "rojo" to "red"
        )

        for ((spanish, suffix) in colors) {
            val name = "cream_icon_$suffix"
            val output = directory.resolve("android/drawable-nodpi/$name.png")
            val source = sources["icono-$spanish.png"]
            if (source == null) {
                Files.deleteIfExists(output.toPath())
                fallbackAliases += """<item type="drawable" name="$name">@drawable/cream_icon_fallback</item>"""
                continue
            }
            val original = checkNotNull(ImageIO.read(source)) { "PNG inválido: ${source.name}" }
            require(original.width == original.height) { "El icono debe ser cuadrado: ${source.name}" }
            val icon = removeBlackBackground(original)
            resize(icon, 192, output)
            if (suffix == "blue") {
                val desktop = directory.resolve("desktop/cream-cloud.png")
                resize(icon, 256, desktop)
                resize(icon, 128, directory.resolve("wiiu/icon.png"))
                val ico = directory.resolve("installer/cream-cloud.ico")
                ico.parentFile.mkdirs()
                val png = desktop.readBytes()
                val header = ByteBuffer.allocate(22).order(ByteOrder.LITTLE_ENDIAN)
                    .putShort(0).putShort(1).putShort(1)
                    .putInt(0).putShort(1).putShort(32).putInt(png.size).putInt(22).array()
                ico.outputStream().use { stream ->
                    stream.write(header)
                    stream.write(png)
                }
            }
        }
        if ("icono-azul.png" !in sources) {
            for (path in listOf("desktop/cream-cloud.png", "wiiu/icon.png", "installer/cream-cloud.ico")) {
                Files.deleteIfExists(directory.resolve(path).toPath())
            }
        }
        val aliases = directory.resolve("android/values/cream_launcher_icons.xml")
        aliases.parentFile.mkdirs()
        aliases.writeText(fallbackAliases.joinToString("\n", "<resources>\n", "\n</resources>\n"))
    }

    private fun removeBlackBackground(icon: BufferedImage): BufferedImage {
        val width = icon.width
        val height = icon.height
        val pixels = icon.getRGB(0, 0, width, height, null, 0, width)
        val visited = BooleanArray(pixels.size)
        val queue = IntArray(pixels.size)
        var next = 0
        var count = 0

        fun visit(index: Int) {
            if (visited[index]) return
            visited[index] = true
            val pixel = pixels[index]
            val brightest = maxOf(pixel shr 16 and 255, pixel shr 8 and 255, pixel and 255)
            val darkest = minOf(pixel shr 16 and 255, pixel shr 8 and 255, pixel and 255)
            val alpha = pixel ushr 24
            // Only cross transparent or nearly neutral black pixels connected to the image border.
            if (alpha == 0 || (brightest <= 22 && brightest - darkest <= 8)) {
                pixels[index] = 0
                queue[count++] = index
            }
        }

        for (x in 0 until width) {
            visit(x)
            visit((height - 1) * width + x)
        }
        for (y in 0 until height) {
            visit(y * width)
            visit(y * width + width - 1)
        }
        while (next < count) {
            val index = queue[next++]
            val x = index % width
            if (x > 0) visit(index - 1)
            if (x < width - 1) visit(index + 1)
            if (index >= width) visit(index - width)
            if (index < pixels.size - width) visit(index + width)
        }
        return BufferedImage(width, height, BufferedImage.TYPE_INT_ARGB).apply {
            setRGB(0, 0, width, height, pixels, 0, width)
        }
    }

    private fun resize(icon: BufferedImage, size: Int, output: File) {
        output.parentFile.mkdirs()
        val image = BufferedImage(size, size, BufferedImage.TYPE_INT_ARGB)
        val graphics = image.createGraphics()
        try {
            graphics.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BICUBIC)
            graphics.drawImage(icon, 0, 0, size, size, null)
        } finally {
            graphics.dispose()
        }
        ImageIO.write(image, "png", output)
    }
}

tasks.register<GenerateCreamCloudIcons>("generateCreamCloudIcons") {
    sourceIcons.from(fileTree("iconos/paquetes") {
        include("icono-azul.png", "icono-cafe.png", "icono-amarillo.png", "icono-verde.png", "icono-rojo.png")
    })
    outputDirectory.set(layout.buildDirectory.dir("generated/creamCloudIcons"))
}
