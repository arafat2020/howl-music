package com.howl.music.ui.theme

import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.staticCompositionLocalOf

internal enum class MotionMode { Full, Reduced, Off }

internal val LocalMotionMode = staticCompositionLocalOf { MotionMode.Full }

internal object HowlMotion {
    const val PressedScale = 0.97f
    const val PressedAlpha = 0.82f

    fun <T> settle() = spring<T>(dampingRatio = 0.9f, stiffness = Spring.StiffnessMediumLow)
    fun press() = spring<Float>(dampingRatio = Spring.DampingRatioNoBouncy, stiffness = Spring.StiffnessMedium)
    fun <T> fade() = tween<T>(durationMillis = 150)
    fun <T> reducedFade() = tween<T>(durationMillis = 90)
}

/** Slow highlight travel for one surface. Static when motion is reduced or off. */
@Composable
internal fun silkDrift(): Float =
    if (LocalMotionMode.current == MotionMode.Full) silkDriftActive() else 0.42f

@Composable
private fun silkDriftActive(): Float {
    val transition = rememberInfiniteTransition(label = "silk-drift")
    val drift by transition.animateFloat(
        initialValue = 0.12f,
        targetValue = 0.88f,
        animationSpec = infiniteRepeatable(
            tween(durationMillis = 6_400, easing = FastOutSlowInEasing),
            RepeatMode.Reverse,
        ),
        label = "silk-drift-value",
    )
    return drift
}
