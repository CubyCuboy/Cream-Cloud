package com.cremacloud

import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.unit.dp
import com.cremacloud.ui.WorkspaceWallpaper
import com.cremacloud.ui.decorationPath


/** Theme-tinted illustration; no recurring layout or animation work. */
internal fun Modifier.workspaceWallpaper(base: Color, accent: Color, aero: Boolean, artwork: WorkspaceWallpaper = WorkspaceWallpaper.ORIGINAL): Modifier = drawWithCache {
    val dark = base.luminance() < .35f
    val top = lerp(base, if (aero && !dark) Color.White else accent, if (aero) .25f else .045f)
    val bottom = lerp(base, accent, if (aero && !dark) .22f else if (dark) .08f else .09f)
    val wash = Brush.verticalGradient(0f to top, .47f to base, 1f to bottom)
    val glow = if (aero) Brush.radialGradient(
        listOf(lerp(base, Color.White, if (dark) .07f else .68f), Color.Transparent),
        center = Offset(size.width * .31f, size.height * .17f),
        radius = size.maxDimension.coerceAtLeast(1f) * .55f
    ) else null

    val linework = decorationPath(artwork,size.width,size.height,64.dp.toPx())
    val patternInk = accent.copy(alpha=if(dark) .14f else .11f)
    onDrawBehind {
        drawRect(wash)
        glow?.let { drawRect(it) }
        if(artwork != WorkspaceWallpaper.ORIGINAL) drawPath(linework,patternInk,style=Stroke(1.dp.toPx(),cap=StrokeCap.Round))
    }
}

internal fun Modifier.coffeeSteamIllustration(base: Color, accent: Color): Modifier = drawWithCache {
    val dark = base.luminance() < .35f
    val artScale = minOf(size.width * .94f / 420f, size.height / 650f)
    val left = (size.width - 420f * artScale) / 2f
    val y = (size.height - 650f * artScale) / 2f
    val ink = if (dark) lerp(accent, Color.White, .38f) else lerp(accent, base, .04f)
    val vaporBrush = Brush.verticalGradient(
        0f to ink.copy(alpha = .26f),
        .55f to ink.copy(alpha = .35f),
        1f to ink.copy(alpha = .24f),
        startY = 60f, endY = 555f
    )
    val silhouette = Stroke(2.55f, cap = StrokeCap.Round, join = StrokeJoin.Round)
    val fine = Stroke(1.65f, cap = StrokeCap.Round, join = StrokeJoin.Round)
    onDrawBehind {
        if (artScale > 0f) withTransform({
            translate(left, y)
            scale(artScale, artScale, pivot = Offset.Zero)
        }) {
            drawPath(coffeeVapor, vaporBrush, style = silhouette)
            drawPath(coffeeVaporEcho, ink.copy(alpha = .13f), style = fine)
            drawPath(coffeeDeviceDetails, ink.copy(alpha = .24f), style = fine)
            drawPath(coffeeCup, ink.copy(alpha = .10f))
            drawPath(coffeeCup, ink.copy(alpha = .39f), style = silhouette)
            drawPath(coffeeSaucer, ink.copy(alpha = .20f), style = fine)
        }
    }
}

// Each device sits in a bend of the two wisps rising from the rim. The two
// paths meet to form the cloud, rather than repeating it as a separate stamp.
private val coffeeVapor = art("""
    M190 552 C153 522 153 478 189 449 C211 431 241 421 235 398
    C230 376 194 378 177 360 C169 351 166 343 170 332
    M170 332 H127 Q108 332 108 313 V271 Q108 253 127 253
    H212 Q229 253 229 270 V314 Q229 332 211 332 H170
    M136 253 C145 236 116 230 127 198
    C134 179 162 172 171 152 C176 141 176 129 175 119
    M229 552 C204 528 208 495 235 471
    C255 453 301 436 321 419
    M321 419 H281 Q273 419 273 411 V366 Q273 357 281 357
    H338 Q346 357 346 366 V411 Q346 419 338 419 H321 V430 M304 430 H338
    M346 380 C364 365 366 354 353 341 C336 311 296 307 280 275
    C269 252 281 228 301 211
    M301 211 H291 Q284 211 284 204 V155 Q284 148 291 148 H313
    Q320 148 320 155 V204 Q320 211 313 211 H301
    M304 148 C305 128 279 116 258 115
    M142 431 C130 453 103 473 77 466 Q62 463 62 449 V383 Q62 373 72 373
    H122 Q132 373 132 383 V448 Q132 458 122 458 H76
    M142 431 C157 408 163 384 177 360
    M175 119 H146 C121 119 109 105 111 88 C112 73 126 63 141 63
    C146 42 164 31 183 33 C193 5 228 0 249 19 C260 28 265 41 266 53
    C290 49 313 65 313 87 C313 105 298 119 272 119 H258
""")

private val coffeeDeviceDetails = art("""
    M136 269 H201 Q205 269 205 273 V311 Q205 315 201 315 H136
    Q132 315 132 311 V273 Q132 269 136 269 Z
    M119 287 H129 M124 282 V292 M117 306 H122 M216 281 H219 M214 291 H217 M222 304 H225
    M71 387 H123 V441 H71 Z M92 449 H103
    M280 366 H339 V401 H280 Z M305 409 H314
    M291 159 H313 V196 H291 Z M298 203 H306
""")

private val coffeeVaporEcho = art("""
    M174 544 C146 517 146 487 165 463
    M243 548 C299 518 302 487 273 476
    M153 234 C172 210 193 215 206 191 C218 170 205 147 210 125
    M336 318 C357 325 369 342 370 359
    M135 85 Q140 75 153 76 M205 34 Q223 19 240 32
""")

private val coffeeSaucer = art("""
    M114 623 C157 640 280 641 319 621 M140 640 C180 650 256 652 293 639
""")

// Cup, handle and coffee bean traced from the same launcher art as the welcome.
private val coffeeCup = art("""
    M131.0 554.9 C130.7 548.8 144.1 546.2 163.5 546.2 C183.2 546.0 207.9 545.5 225.3 546.7 C244.1 547.2 259.3 547.2 257.8 555.6 C258.4 576.5 247.0 603.3 227.3 617.7 C224.5 619.6 220.8 621.0 217.1 621.0 C210.5 621.0 180.3 621.0 174.0 621.0 C166.6 620.7 162.3 617.7 158.1 614.4 C140.4 600.0 130.4 578.0 131.0 554.9 Z
    M250.4 562.7 C268.4 554.2 283.5 557.8 289.5 568.6 C298.6 584.5 284.6 602.6 259.3 606.4 C250.1 607.8 241.0 608.5 231.9 606.6 C231.9 604.0 235.0 598.2 237.6 595.6 C256.4 601.7 272.9 592.3 275.5 582.0 C279.2 570.7 268.4 565.7 255.0 573.0 C253.5 570.7 251.6 566.4 250.4 562.7 Z
    M177.2 602.9 C162.3 592.3 182.9 569.0 202.5 567.1 C219.6 564.8 229.9 576.1 222.5 591.1 C216.8 603.1 204.0 610.2 191.1 610.4 C182.9 610.6 180.9 607.6 177.2 602.9 Z
    M174.6 603.3 C175.2 598.4 180.0 594.9 186.6 593.0 C197.4 589.7 196.0 586.7 204.2 578.9 C209.1 574.2 217.6 571.9 222.5 574.7 C217.1 574.4 210.2 578.0 207.1 582.4 C201.7 590.4 196.8 594.6 187.1 597.0 C180.6 599.1 177.5 602.4 178.6 605.9 C177.5 605.0 176.0 604.3 174.6 603.3 Z
""")

private fun art(data: String): Path = PathParser().parsePathString(data).toPath()

