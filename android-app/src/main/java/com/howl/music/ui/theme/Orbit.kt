package com.howl.music.ui.theme

import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.lerp

/** Compact cousin of the Pulse orbit: tilted rings and a lit core, scaled to the canvas. */
internal fun DrawScope.drawGlassOrbit(
    spinDegrees: Float,
    lime: Color,
    violet: Color,
    warm: Color,
    shadow: Color,
) {
    val unit = size.minDimension
    val origin = center
    rotate(spinDegrees - 16f, origin) {
        for (ring in 0..2) {
            val spread = ring / 2f
            val xRadius = unit * (0.34f + spread * 0.14f)
            val yRadius = xRadius * (0.36f + spread * 0.08f)
            val topLeft = origin - Offset(xRadius, yRadius)
            val bounds = Size(xRadius * 2f, yRadius * 2f)
            val ink = when (ring) {
                0 -> violet
                1 -> lime
                else -> warm
            }
            val weight = unit * 0.014f
            drawOval(ink.copy(alpha = 0.26f), topLeft, bounds, style = Stroke(weight))
            drawArc(
                shadow.copy(alpha = 0.55f),
                startAngle = 18f,
                sweepAngle = 150f,
                useCenter = false,
                topLeft = topLeft + Offset(0f, weight),
                size = bounds,
                style = Stroke(weight * 1.35f, cap = StrokeCap.Round),
            )
            drawArc(
                ink.copy(alpha = 0.92f),
                startAngle = 206f,
                sweepAngle = 128f,
                useCenter = false,
                topLeft = topLeft,
                size = bounds,
                style = Stroke(weight * 1.7f, cap = StrokeCap.Round),
            )
        }
    }
    val coreRadius = unit * 0.075f
    val light = origin - Offset(coreRadius * 0.34f, coreRadius * 0.4f)
    drawCircle(
        brush = Brush.radialGradient(
            colors = listOf(lerp(violet, lime, 0.48f), violet.copy(alpha = 0.85f), shadow),
            center = light,
            radius = coreRadius * 1.7f,
        ),
        radius = coreRadius,
        center = origin,
    )
    drawCircle(lime.copy(alpha = 0.85f), coreRadius * 0.16f, light)
}
