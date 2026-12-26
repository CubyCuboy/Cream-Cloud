package com.cremacloud.ui

import androidx.compose.animation.ContentTransform
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith

private val EnterWorkspace = CubicBezierEasing(.16f, 1f, .30f, 1f)

/** Short, shallow motion: preserve context and let the content settle before the next tap. */
internal fun workspacePanelMotion(
    direction: Int, travelLimitPx: Int, settings: Boolean = false, reduced: Boolean=false
): ContentTransform {
    if(reduced) return fadeIn(tween(0)) togetherWith fadeOut(tween(0))
    val duration = if (settings) 240 else 215
    return ((fadeIn(tween(durationMillis = duration - 40, delayMillis = 30)) +
        slideInHorizontally(tween(duration, easing = EnterWorkspace)) { width ->
            direction * (width / 6).coerceAtMost(travelLimitPx)
        }) togetherWith (fadeOut(tween(115)) +
        slideOutHorizontally(tween(170, easing = FastOutSlowInEasing)) { width ->
            -direction * (width / 10).coerceAtMost(travelLimitPx * 2 / 3)
        })).apply { targetContentZIndex = 1f }
}
