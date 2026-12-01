package com.howl.music.ui.visualizer

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import com.howl.music.bridge.AnalysisSnapshot
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.player.PlaybackUiState
import com.howl.music.ui.theme.HowlGlass
import com.howl.music.ui.theme.HowlSpacing
import com.howl.music.ui.theme.LocalMotionMode
import com.howl.music.ui.theme.MotionMode
import kotlinx.coroutines.delay
import kotlin.math.cos
import kotlin.math.log10
import kotlin.math.sin
import kotlin.math.roundToInt

private enum class Style { Pulse, Levels }

private data class VisualizerLevels(val peak: Float = 0f, val rms: Float = 0f)

@Composable
internal fun VisualizerScreen(
    playback: PlaybackUiState,
    readAnalysis: suspend () -> AnalysisSnapshot,
    onToggle: () -> Unit,
    onBack: () -> Unit,
) {
    var style by rememberSaveable { mutableStateOf(Style.Pulse) }
    val reducedMotion = LocalMotionMode.current != MotionMode.Full
    val owner = LocalLifecycleOwner.current
    val read by rememberUpdatedState(readAnalysis)
    val animate = playback.isPlaying && !reducedMotion
    val levels = produceState(VisualizerLevels(), animate, playback.mediaId, owner) {
        value = VisualizerLevels()
        if (animate) {
            owner.lifecycle.repeatOnLifecycle(Lifecycle.State.RESUMED) {
                var peak = 0f
                var rms = 0f
                try {
                    while (true) {
                        val sample = read()
                        peak = smooth(peak, sample.peak)
                        rms = smooth(rms, sample.rms)
                        value = VisualizerLevels(displayLevel(peak), displayLevel(rms))
                        delay(50)
                    }
                } finally {
                    value = VisualizerLevels()
                }
            }
        }
    }
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val visualHeight = (maxHeight * 0.48f).coerceIn(160.dp, 480.dp)
        Column(
            modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(HowlSpacing.Screen),
            verticalArrangement = Arrangement.spacedBy(HowlSpacing.Large),
        ) {
            Row(
                Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Large),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                HowlButton("Back", onBack, primary = false)
                Text("Visualizer", style = MaterialTheme.typography.headlineMedium,
                    modifier = Modifier.semantics { heading() })
            }
            HowlGlass(
                modifier = Modifier.fillMaxWidth().height(visualHeight),
                tint = MaterialTheme.colorScheme.surface.copy(alpha = 0.35f),
                elevation = 14.dp,
            ) {
                LevelCanvas(style, reducedMotion, { levels.value }, Modifier.fillMaxSize())
            }
            Column(verticalArrangement = Arrangement.spacedBy(HowlSpacing.ExtraSmall)) {
                Text(
                    playback.title ?: "Nothing playing",
                    style = MaterialTheme.typography.headlineSmall,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
                playback.artist?.takeIf { it.isNotBlank() }?.let {
                    Text(it, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                if (reducedMotion) Text("Reduced motion", color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
            HowlGlass(
                modifier = Modifier.fillMaxWidth(),
                tint = MaterialTheme.colorScheme.surface.copy(alpha = 0.78f),
                frost = true,
            ) {
            Row(
                Modifier.fillMaxWidth().selectableGroup().padding(HowlSpacing.Small),
                horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Style.entries.forEach { choice ->
                    FilterChip(
                        selected = style == choice,
                        onClick = { style = choice },
                        label = { Text(choice.name) },
                    )
                }
                HowlButton(
                    if (playback.playRequested) "Pause" else "Play",
                    onToggle,
                    Modifier.weight(1f),
                    enabled = playback.canToggle,
                )
            }
            }
        }
    }
}

@Composable
private fun LevelCanvas(
    style: Style,
    reducedMotion: Boolean,
    readLevels: () -> VisualizerLevels,
    modifier: Modifier,
) {
    val colors = MaterialTheme.colorScheme
    Canvas(
        modifier.clip(MaterialTheme.shapes.extraLarge).drawWithCache {
            val stage = Brush.radialGradient(
                listOf(lerp(colors.surfaceContainerLowest, colors.secondaryContainer, 0.64f),
                    colors.surfaceContainerLowest),
                center = Offset(size.width * 0.48f, size.height * 0.38f),
                radius = size.maxDimension * 0.78f,
            )
            onDrawBehind { drawRect(stage) }
        },
    ) {
        val levels = if (reducedMotion) VisualizerLevels(0.58f, 0.35f) else readLevels()
        val peak = levels.peak
        val rms = levels.rms
        val radius = size.minDimension / 2
        when (style) {
            Style.Pulse -> drawOrbit(peak, rms, colors.primary, colors.secondary, colors.surfaceContainerLowest)
            Style.Levels -> {
                val width = size.width * 0.7f
                val height = radius * 0.13f
                val left = (size.width - width) / 2
                val shape = CornerRadius(height / 2)
                drawRoundRect(colors.outlineVariant, Offset(left, center.y - height * 1.55f),
                    Size(width, height), shape)
                drawRoundRect(colors.outlineVariant, Offset(left, center.y + height * 0.55f),
                    Size(width, height), shape)
                drawRoundRect(colors.primary, Offset(left, center.y - height * 1.55f),
                    Size(width * peak, height), shape)
                drawRoundRect(colors.secondary, Offset(left, center.y + height * 0.55f),
                    Size(width * rms, height), shape)
            }
        }
    }
}

private fun DrawScope.drawOrbit(peak: Float, rms: Float, lime: Color, violet: Color, shadow: Color) {
    val unit = size.minDimension
    val origin = Offset(center.x, size.height * 0.46f)
    val horizon = Offset(center.x, size.height * 0.66f)
    val fine = 1.dp.toPx()

    // Shallow perspective grid anchors the floating record-like rings.
    for (column in -4..4) {
        val foot = Offset(center.x + size.width * column / 6f, size.height)
        drawLine(violet.copy(alpha = 0.12f), horizon, foot, fine)
    }
    for (row in 1..6) {
        val progress = row / 6f
        val y = horizon.y + (size.height - horizon.y) * progress * progress
        val halfWidth = size.width * (0.14f + progress * 0.46f)
        drawLine(violet.copy(alpha = 0.14f * progress),
            Offset(center.x - halfWidth, y), Offset(center.x + halfWidth, y), fine)
    }

    val coreRadius = unit * (0.095f + rms * 0.045f)
    val light = origin - Offset(coreRadius * 0.36f, coreRadius * 0.38f)
    drawCircle(
        brush = Brush.radialGradient(
            colors = listOf(lerp(violet, lime, 0.42f), violet.copy(alpha = 0.72f), shadow),
            center = light,
            radius = coreRadius * 1.5f,
        ),
        radius = coreRadius,
        center = origin,
    )
    drawCircle(lime.copy(alpha = 0.48f + peak * 0.4f), coreRadius * 0.10f, light)

    rotate(-17f, origin) {
        for (ring in 0..3) {
            val spread = ring / 3f
            val xRadius = unit * (0.18f + spread * 0.18f + peak * 0.04f)
            val yRadius = xRadius * (0.33f + spread * 0.15f + rms * 0.12f)
            val bounds = Size(xRadius * 2, yRadius * 2)
            val topLeft = origin - Offset(xRadius, yRadius)
            val ink = lerp(violet, lime, 0.24f + spread * 0.68f)
            val weight = unit * (0.006f + spread * 0.007f)
            val outline = Stroke(weight, cap = StrokeCap.Round)
            drawOval(ink.copy(alpha = 0.24f), topLeft, bounds, style = outline)
            // The lit front edge sits over an offset darker edge to suggest thickness.
            drawArc(shadow.copy(alpha = 0.72f), 12f, 155f, false,
                topLeft + Offset(0f, weight), bounds, style = Stroke(weight * 1.45f))
            drawArc(ink.copy(alpha = 0.72f + peak * 0.28f), 12f, 155f, false,
                topLeft, bounds, style = outline)
            val angle = (ring * 1.56 + peak * 0.65 + 0.25)
            val marker = origin + Offset(xRadius * cos(angle).toFloat(), yRadius * sin(angle).toFloat())
            drawCircle(ink.copy(alpha = 0.18f), weight * 2.1f, marker)
            drawCircle(ink, weight * 0.82f, marker)
        }
    }
}

private fun smooth(previous: Float, next: Float): Float =
    previous + (next - previous) * if (next > previous) 0.55f else 0.2f

private fun displayLevel(level: Float): Float {
    if (level <= 0f) return 0f
    val fraction = ((20f * log10(level) + 48f) / 48f).coerceIn(0f, 1f)
    // Skip redraws when a level changes by less than a display step.
    return (fraction * 64f).roundToInt() / 64f
}
