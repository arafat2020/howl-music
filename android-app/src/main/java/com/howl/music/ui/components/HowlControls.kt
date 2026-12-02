package com.howl.music.ui.components

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.howl.music.ui.theme.HowlMotion
import com.howl.music.ui.theme.HowlSpacing
import com.howl.music.ui.theme.LocalMotionMode
import com.howl.music.ui.theme.MotionMode

@Composable
fun HowlButton(
    label: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    primary: Boolean = true,
) {
    val tone = MaterialTheme.colorScheme
    val shape = MaterialTheme.shapes.medium
    val interaction = remember { MutableInteractionSource() }
    val gloss = if (primary) lerp(tone.primary, tone.onPrimaryContainer, 0.72f) else tone.onSurface
    Button(
        onClick = onClick,
        modifier = modifier.heightIn(min = HowlSpacing.TouchTarget).clip(shape).drawWithCache {
            val sheen = Brush.linearGradient(
                0f to gloss.copy(alpha = if (primary) 0.50f else 0.18f),
                0.46f to Color.Transparent,
                start = Offset(0f, 0f),
                end = Offset(size.width, size.height * 0.9f),
            )
            onDrawWithContent {
                drawContent()
                if (enabled) drawRect(sheen)
            }
        },
        enabled = enabled,
        shape = shape,
        interactionSource = interaction,
        contentPadding = PaddingValues(horizontal = 12.dp, vertical = 8.dp),
        colors = ButtonDefaults.buttonColors(
            containerColor = if (primary) tone.primary else tone.surface.copy(alpha = 0.74f),
            contentColor = if (primary) tone.onPrimary else tone.onSurface,
            disabledContainerColor = tone.surfaceVariant.copy(alpha = 0.55f),
            disabledContentColor = tone.onSurfaceVariant.copy(alpha = 0.72f),
        ),
        border = if (enabled) BorderStroke(
            1.dp,
            if (primary) tone.onPrimaryContainer.copy(alpha = 0.45f) else tone.outlineVariant.copy(alpha = 0.85f),
        ) else null,
        elevation = ButtonDefaults.buttonElevation(
            defaultElevation = if (primary) 2.dp else 0.dp,
            pressedElevation = 0.dp,
            disabledElevation = 0.dp,
        ),
    ) {
        PressFeedback(interaction) {
            Text(label, style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.SemiBold)
        }
    }
}

@Composable
fun HowlIconButton(
    label: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    active: Boolean = false,
    primary: Boolean = false,
    shape: Shape? = null,
    icon: @Composable () -> Unit,
) {
    val interaction = remember { MutableInteractionSource() }
    val tone = MaterialTheme.colorScheme
    val colors = when {
        primary -> IconButtonDefaults.filledIconButtonColors(
            containerColor = tone.primary,
            contentColor = tone.onPrimary,
            disabledContainerColor = tone.surfaceVariant.copy(alpha = 0.55f),
            disabledContentColor = tone.onSurfaceVariant.copy(alpha = 0.72f),
        )
        active -> IconButtonDefaults.filledIconButtonColors(
            containerColor = tone.secondaryContainer,
            contentColor = tone.onSecondaryContainer,
            disabledContainerColor = tone.surfaceVariant.copy(alpha = 0.55f),
            disabledContentColor = tone.onSurfaceVariant.copy(alpha = 0.72f),
        )
        else -> IconButtonDefaults.filledIconButtonColors(
            containerColor = tone.surface.copy(alpha = 0.74f),
            contentColor = tone.onSurface,
            disabledContainerColor = tone.surfaceVariant.copy(alpha = 0.55f),
            disabledContentColor = tone.onSurfaceVariant.copy(alpha = 0.72f),
        )
    }
    val gloss = when {
        primary -> lerp(tone.primary, tone.onPrimaryContainer, 0.7f)
        active -> tone.onSecondaryContainer
        else -> tone.onSurface
    }
    val resolvedShape = shape ?: MaterialTheme.shapes.medium
    FilledIconButton(
        onClick = onClick,
        modifier = modifier.size(HowlSpacing.TouchTarget)
            .semantics { contentDescription = label }
            .clip(resolvedShape)
            .drawWithCache {
                val sheen = Brush.linearGradient(
                    0f to gloss.copy(alpha = if (primary) 0.52f else 0.18f),
                    0.42f to Color.Transparent,
                    start = Offset(size.width * 0.15f, 0f),
                    end = Offset(size.width * 0.85f, size.height * 0.72f),
                )
                onDrawWithContent {
                    drawContent()
                    if (enabled) drawRect(sheen)
                }
            },
        enabled = enabled,
        shape = resolvedShape,
        colors = colors,
        interactionSource = interaction,
    ) {
        PressFeedback(interaction, icon)
    }
}

@Composable
private fun PressFeedback(interaction: MutableInteractionSource, content: @Composable () -> Unit) {
    val pressed by interaction.collectIsPressedAsState()
    val feedback = if (LocalMotionMode.current == MotionMode.Full) {
        val scale by animateFloatAsState(
            if (pressed) HowlMotion.PressedScale else 1f, HowlMotion.press(), label = "Button press",
        )
        Modifier.graphicsLayer {
            scaleX = scale
            scaleY = scale
        }
    } else if (pressed) {
        Modifier.graphicsLayer { alpha = HowlMotion.PressedAlpha }
    } else {
        Modifier
    }
    Box(feedback, contentAlignment = Alignment.Center) {
        content()
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HowlSlider(
    label: String,
    value: Float,
    onValueChange: (Float) -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    range: ClosedFloatingPointRange<Float> = 0f..1f,
    steps: Int = 0,
    onValueChangeFinished: (() -> Unit)? = null,
    reference: Float? = null,
) {
    val colors = MaterialTheme.colorScheme
    val accent = if (enabled) colors.primary else colors.onSurfaceVariant
    val trackColor = colors.outlineVariant
    fun fraction(v: Float): Float {
        val span = range.endInclusive - range.start
        return if (span > 0f) ((v - range.start) / span).coerceIn(0f, 1f) else 0f
    }
    Slider(
        value = value,
        onValueChange = onValueChange,
        modifier = modifier.heightIn(min = HowlSpacing.TouchTarget).semantics { contentDescription = label },
        enabled = enabled,
        valueRange = range,
        steps = steps,
        onValueChangeFinished = onValueChangeFinished,
        thumb = {
            Box(
                Modifier.size(16.dp).drawWithCache {
                    val bead = Brush.radialGradient(
                        listOf(lerp(accent, colors.onPrimaryContainer, 0.62f), accent),
                        center = Offset(size.width * 0.36f, size.height * 0.30f),
                        radius = size.minDimension,
                    )
                    onDrawBehind { drawCircle(bead) }
                },
            )
        },
        track = { state ->
            Canvas(Modifier.fillMaxWidth().height(20.dp)) {
                val neutral = size.width * fraction(reference ?: range.start)
                val position = size.width * fraction(state.value)
                val y = center.y
                val weight = 5.dp.toPx()
                drawLine(
                    trackColor,
                    Offset(0f, y),
                    Offset(size.width, y),
                    strokeWidth = weight,
                    cap = StrokeCap.Round,
                )
                if (reference != null) {
                    drawLine(
                        colors.outline,
                        Offset(neutral, y - 6.dp.toPx()),
                        Offset(neutral, y + 6.dp.toPx()),
                        strokeWidth = 1.dp.toPx(),
                    )
                }
                if (neutral != position) {
                    val start = minOf(neutral, position)
                    val end = maxOf(neutral, position)
                    val ink = Brush.horizontalGradient(
                        listOf(accent.copy(alpha = 0.78f), lerp(accent, colors.onPrimaryContainer, 0.42f)),
                        startX = start,
                        endX = end.coerceAtLeast(start + 1f),
                    )
                    drawLine(
                        ink,
                        Offset(neutral, y),
                        Offset(position, y),
                        strokeWidth = weight,
                        cap = StrokeCap.Round,
                    )
                }
            }
        },
    )
}
