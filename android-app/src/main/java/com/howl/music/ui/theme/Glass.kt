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
    elevation: Dp = 6.dp,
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
                    ambientColor = colors.secondary.copy(alpha = if (dark) 0.22f else 0.10f),
                    spotColor = colors.background.copy(alpha = if (dark) 0.48f else 0.14f),
                )
                .clip(shape)
                .border(
                    width = 1.dp,
                    brush = Brush.linearGradient(
                        0f to sheen.copy(alpha = if (dark) 0.50f else 0.86f),
                        0.42f to colors.outlineVariant.copy(alpha = if (dark) 0.28f else 0.55f),
                        1f to HowlPalette.PurpleSilk.copy(alpha = if (dark) 0.42f else 0.36f),
                    ),
                    shape = shape,
                ),
        ) {
            if (frost) {
                Box(
                    Modifier
                        .matchParentSize()
                        .graphicsLayer {
                            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S && blurFrost) {
                                renderEffect = RenderEffect
                                    .createBlurEffect(28f, 28f, Shader.TileMode.CLAMP)
                                    .asComposeRenderEffect()
                            }
                        }
                        .drawWithCache {
                            val violet = colors.secondary.copy(alpha = if (dark) 0.58f else 0.26f)
                            val lime = colors.primary.copy(alpha = if (dark) 0.38f else 0.20f)
                            val warm = colors.tertiary.copy(alpha = if (dark) 0.26f else 0.14f)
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
                        0f to lerp(tint, sheen, if (dark) 0.20f else 0.48f),
                        0.16f to lerp(tint, HowlPalette.PurpleSilk, if (dark) 0.07f else 0.04f),
                        0.48f to tint,
                        1f to lerp(tint, colors.background, if (dark) 0.40f else 0.08f),
                    )
                    val gleam = Brush.linearGradient(
                        0f to Color.Transparent,
                        0.16f to sheen.copy(alpha = if (dark) 0.08f else 0.26f),
                        0.34f to HowlPalette.LimeSilk.copy(alpha = if (dark) 0.13f else 0.20f),
                        0.52f to Color.Transparent,
                        0.80f to HowlPalette.OrangeSilk.copy(alpha = if (dark) 0.07f else 0.10f),
                        1f to Color.Transparent,
                        start = Offset(size.width * -0.04f, size.height * 0.02f),
                        end = Offset(size.width * 1.04f, size.height * 0.74f),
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
