package com.howl.music.ui.player

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.size
import androidx.compose.material3.LocalContentColor
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp

/** Shared glyph size so every transport icon sits in the same optical box. */
private val GlyphSize = 20.dp

@Composable
internal fun BackGlyph() {
    val tint = LocalContentColor.current
    Canvas(Modifier.size(GlyphSize)) {
        val width = size.width
        val height = size.height
        drawPath(Path().apply {
            moveTo(width * 0.63f, height * 0.2f)
            lineTo(width * 0.32f, height * 0.5f)
            lineTo(width * 0.63f, height * 0.8f)
        }, tint, style = Stroke(width * 0.11f, cap = StrokeCap.Round))
    }
}

@Composable
internal fun PlayPauseGlyph(playing: Boolean, modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val cx = size.width * 0.5f
        val cy = size.height * 0.5f
        if (playing) {
            val barW = size.width * 0.18f
            val barH = size.height * 0.62f
            val gap = size.width * 0.14f
            drawRect(tint, topLeft = Offset(cx - gap - barW, cy - barH / 2f), size = Size(barW, barH))
            drawRect(tint, topLeft = Offset(cx + gap, cy - barH / 2f), size = Size(barW, barH))
        } else {
            // Shift slightly right so the triangle reads centered in the button.
            val left = size.width * 0.30f
            val right = size.width * 0.78f
            drawPath(Path().apply {
                moveTo(left, size.height * 0.18f)
                lineTo(right, cy)
                lineTo(left, size.height * 0.82f)
                close()
            }, tint)
        }
    }
}

@Composable
internal fun SkipBackGlyph(modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val stroke = Stroke(width = size.width * 0.11f, cap = StrokeCap.Round)
        val cy = size.height * 0.5f
        val barX = size.width * 0.22f
        drawLine(tint, Offset(barX, size.height * 0.22f), Offset(barX, size.height * 0.78f),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawPath(Path().apply {
            moveTo(size.width * 0.78f, size.height * 0.22f)
            lineTo(size.width * 0.38f, cy)
            lineTo(size.width * 0.78f, size.height * 0.78f)
        }, tint, style = stroke)
    }
}

@Composable
internal fun SkipForwardGlyph(modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val stroke = Stroke(width = size.width * 0.11f, cap = StrokeCap.Round)
        val cy = size.height * 0.5f
        val barX = size.width * 0.78f
        drawPath(Path().apply {
            moveTo(size.width * 0.22f, size.height * 0.22f)
            lineTo(size.width * 0.62f, cy)
            lineTo(size.width * 0.22f, size.height * 0.78f)
        }, tint, style = stroke)
        drawLine(tint, Offset(barX, size.height * 0.22f), Offset(barX, size.height * 0.78f),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
    }
}

@Composable
internal fun SeekBackGlyph(modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val stroke = Stroke(width = size.width * 0.11f, cap = StrokeCap.Round)
        val pad = size.width * 0.14f
        drawArc(tint, startAngle = 50f, sweepAngle = 260f, useCenter = false,
            topLeft = Offset(pad, pad),
            size = Size(size.width - pad * 2, size.height - pad * 2),
            style = stroke)
        drawPath(Path().apply {
            moveTo(size.width * 0.22f, size.height * 0.22f)
            lineTo(size.width * 0.22f, size.height * 0.44f)
            lineTo(size.width * 0.42f, size.height * 0.44f)
        }, tint, style = stroke)
    }
}

@Composable
internal fun SeekForwardGlyph(modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val stroke = Stroke(width = size.width * 0.11f, cap = StrokeCap.Round)
        val pad = size.width * 0.14f
        drawArc(tint, startAngle = 230f, sweepAngle = 260f, useCenter = false,
            topLeft = Offset(pad, pad),
            size = Size(size.width - pad * 2, size.height - pad * 2),
            style = stroke)
        drawPath(Path().apply {
            moveTo(size.width * 0.78f, size.height * 0.22f)
            lineTo(size.width * 0.78f, size.height * 0.44f)
            lineTo(size.width * 0.58f, size.height * 0.44f)
        }, tint, style = stroke)
    }
}

@Composable
internal fun ShuffleGlyph(modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val stroke = Stroke(width = size.width * 0.11f, cap = StrokeCap.Round)
        val yTop = size.height * 0.30f
        val yBot = size.height * 0.70f
        drawLine(tint, Offset(size.width * 0.14f, yTop), Offset(size.width * 0.36f, yTop),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawLine(tint, Offset(size.width * 0.36f, yTop), Offset(size.width * 0.64f, yBot),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawLine(tint, Offset(size.width * 0.64f, yBot), Offset(size.width * 0.78f, yBot),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawLine(tint, Offset(size.width * 0.14f, yBot), Offset(size.width * 0.36f, yBot),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawLine(tint, Offset(size.width * 0.36f, yBot), Offset(size.width * 0.64f, yTop),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawLine(tint, Offset(size.width * 0.64f, yTop), Offset(size.width * 0.78f, yTop),
            strokeWidth = stroke.width, cap = StrokeCap.Round)
        drawPath(Path().apply {
            moveTo(size.width * 0.72f, yTop - size.height * 0.12f)
            lineTo(size.width * 0.88f, yTop)
            lineTo(size.width * 0.72f, yTop + size.height * 0.12f)
        }, tint, style = stroke)
        drawPath(Path().apply {
            moveTo(size.width * 0.72f, yBot - size.height * 0.12f)
            lineTo(size.width * 0.88f, yBot)
            lineTo(size.width * 0.72f, yBot + size.height * 0.12f)
        }, tint, style = stroke)
    }
}

@Composable
internal fun RepeatGlyph(mode: RepeatUiMode, modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val stroke = Stroke(width = size.width * 0.11f, cap = StrokeCap.Round)
        val loop = Path()
        for (reverse in listOf(false, true)) {
            fun x(value: Float) = size.width * if (reverse) 1f - value else value
            fun y(value: Float) = size.height * if (reverse) 1f - value else value
            loop.moveTo(x(0.15f), y(0.51f))
            loop.lineTo(x(0.15f), y(0.38f))
            loop.quadraticTo(x(0.15f), y(0.26f), x(0.29f), y(0.26f))
            loop.lineTo(x(0.84f), y(0.26f))
            loop.moveTo(x(0.69f), y(0.12f))
            loop.lineTo(x(0.84f), y(0.26f))
            loop.lineTo(x(0.69f), y(0.40f))
        }
        drawPath(loop, tint, style = stroke)
        if (mode == RepeatUiMode.One) {
            drawLine(tint, Offset(size.width * 0.48f, size.height * 0.36f),
                Offset(size.width * 0.48f, size.height * 0.64f),
                strokeWidth = stroke.width, cap = StrokeCap.Round)
            drawLine(tint, Offset(size.width * 0.40f, size.height * 0.42f),
                Offset(size.width * 0.48f, size.height * 0.36f),
                strokeWidth = size.width * 0.08f, cap = StrokeCap.Round)
        }
    }
}

@Composable
internal fun QueueGlyph(modifier: Modifier = Modifier) {
    val tint = LocalContentColor.current
    Canvas(modifier.size(GlyphSize)) {
        val rows = listOf(0.26f, 0.5f, 0.74f)
        for (fraction in rows) {
            val y = size.height * fraction
            drawCircle(tint, radius = size.width * 0.065f, center = Offset(size.width * 0.20f, y))
            drawLine(tint, Offset(size.width * 0.34f, y), Offset(size.width * 0.84f, y),
                strokeWidth = size.width * 0.11f, cap = StrokeCap.Round)
        }
    }
}

internal enum class RepeatUiMode { Off, All, One }
