package com.howl.music.ui.theme

import android.graphics.RenderEffect
import android.graphics.Shader
import android.os.Build
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.asComposeRenderEffect
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

/**
 * Frosted panel built only from the current color scheme.
 * API 31+ blurs a colored wash behind the tint. Older releases keep the same
 * wash as soft radial gradients so the shape still reads as glass.
 */
@Composable
internal fun HowlGlass(
    modifier: Modifier = Modifier,
    shape: Shape = MaterialTheme.shapes.large,
    tint: Color = MaterialTheme.colorScheme.surface.copy(alpha = 0.78f),
    contentColor: Color = MaterialTheme.colorScheme.onSurface,
    frost: Boolean = false,
    elevation: Dp = 10.dp,
    content: @Composable BoxScope.() -> Unit,
) {
    val colors = MaterialTheme.colorScheme
    val dark = colors.background.luminance() < 0.5f
    val sheen = if (dark) colors.onSurface else colors.surfaceContainerLowest
    val blurFrost = frost && remember { canBlurBackdrop() }
    CompositionLocalProvider(LocalContentColor provides contentColor) {
        Box(
            modifier
                .shadow(
                    elevation = elevation,
                    shape = shape,
                    clip = false,
                    ambientColor = colors.secondary.copy(alpha = if (dark) 0.30f else 0.14f),
                    spotColor = colors.background.copy(alpha = if (dark) 0.66f else 0.20f),
                )
                .clip(shape)
                .border(
                    width = 1.dp,
                    brush = Brush.verticalGradient(
                        listOf(
                            sheen.copy(alpha = if (dark) 0.38f else 0.78f),
                            colors.outlineVariant.copy(alpha = if (dark) 0.50f else 0.85f),
                        ),
                    ),
                    shape = shape,
                ),
        ) {
            if (frost) {
                Box(
                    Modifier
                        .matchParentSize()
                        .graphicsLayer {
                            if (blurFrost) {
                                renderEffect = RenderEffect
                                    .createBlurEffect(36f, 36f, Shader.TileMode.CLAMP)
                                    .asComposeRenderEffect()
                            }
                        }
                        .drawWithCache {
                            val violet = colors.secondary.copy(alpha = if (dark) 0.62f else 0.28f)
                            val lime = colors.primary.copy(alpha = if (dark) 0.42f else 0.22f)
                            val warm = colors.tertiary.copy(alpha = if (dark) 0.30f else 0.16f)
                            onDrawBehind {
                                if (blurFrost) {
                                    drawCircle(violet, size.minDimension * 0.46f, Offset(size.width * 0.02f, 0f))
                                    drawCircle(lime, size.minDimension * 0.30f, Offset(size.width, size.height * 0.08f))
                                    drawCircle(warm, size.minDimension * 0.24f, Offset(size.width * 0.72f, size.height))
                                } else {
                                    drawRect(
                                        Brush.radialGradient(
                                            listOf(violet, Color.Transparent),
                                            center = Offset(0f, 0f),
                                            radius = size.maxDimension * 0.85f,
                                        ),
                                    )
                                    drawRect(
                                        Brush.radialGradient(
                                            listOf(lime, Color.Transparent),
                                            center = Offset(size.width, 0f),
                                            radius = size.maxDimension * 0.6f,
                                        ),
                                    )
                                }
                            }
                        },
                )
            }
            Box(
                Modifier.matchParentSize().drawWithCache {
                    val body = Brush.verticalGradient(
                        0f to lerp(tint, sheen, if (dark) 0.16f else 0.42f),
                        0.22f to tint,
                        1f to lerp(tint, colors.background, if (dark) 0.34f else 0.06f),
                    )
                    val gleam = Brush.linearGradient(
                        colors = listOf(sheen.copy(alpha = if (dark) 0.14f else 0.50f), Color.Transparent),
                        start = Offset(size.width * 0.02f, 0f),
                        end = Offset(size.width * 0.92f, size.height * 0.62f),
                    )
                    onDrawBehind {
                        drawRect(body)
                        drawRect(gleam)
                    }
                },
            )
            content()
        }
    }
}

private fun canBlurBackdrop(): Boolean =
    Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
        runCatching { RenderEffect.createBlurEffect(1f, 1f, Shader.TileMode.CLAMP) }.isSuccess
