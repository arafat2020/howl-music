package com.howl.music.ui.theme

import android.graphics.RenderEffect
import android.graphics.Shader
import android.os.Build
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.shape.CornerSize
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.addOutline
import androidx.compose.ui.graphics.asComposeRenderEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.unit.Density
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
    val borderBrush = Brush.linearGradient(
        0f to sheen.copy(alpha = if (dark) 0.50f else 0.86f),
        0.42f to colors.outlineVariant.copy(alpha = if (dark) 0.28f else 0.55f),
        1f to HowlPalette.PurpleSilk.copy(alpha = if (dark) 0.42f else 0.36f),
    )
    CompositionLocalProvider(LocalContentColor provides contentColor) {
        Box(
            modifier.howlLayers(
                shape = shape,
                fill = Brush.verticalGradient(
                    0f to lerp(tint, sheen, if (dark) 0.20f else 0.48f),
                    0.16f to lerp(tint, HowlPalette.PurpleSilk, if (dark) 0.07f else 0.04f),
                    0.48f to tint,
                    1f to lerp(tint, colors.background, if (dark) 0.40f else 0.08f),
                ),
                sheen = Brush.linearGradient(
                    0f to Color.Transparent,
                    0.16f to sheen.copy(alpha = if (dark) 0.08f else 0.26f),
                    0.34f to HowlPalette.LimeSilk.copy(alpha = if (dark) 0.13f else 0.20f),
                    0.52f to Color.Transparent,
                    0.80f to HowlPalette.OrangeSilk.copy(alpha = if (dark) 0.07f else 0.10f),
                    1f to Color.Transparent,
                ),
                border = borderBrush,
                borderWidth = 1.dp,
                halo = colors.background.copy(alpha = if (elevation > 0.dp && dark) 0.35f else 0f),
                haloWidth = if (elevation > 0.dp) 1.dp else 0.dp,
            ),
        ) {
            if (frost) {
                Box(
                    Modifier
                        .matchParentSize()
                        .clip(shape)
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
            content()
        }
    }
}

private fun canBlurBackdrop(): Boolean =
    Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
        runCatching { RenderEffect.createBlurEffect(1f, 1f, Shader.TileMode.CLAMP) }.isSuccess

/**
 * Fill, sheen, border, and halo share one shape and one center.
 * The border rides a path inset by half its width, so its corner radius is the
 * outer radius minus that inset. The halo grows by the same rule in reverse.
 */
internal fun Modifier.howlLayers(
    shape: Shape,
    fill: Brush,
    sheen: Brush?,
    border: Brush?,
    borderWidth: Dp,
    halo: Color = Color.Transparent,
    haloWidth: Dp = 0.dp,
    sheenOnEdge: Boolean = false,
): Modifier = drawWithCache {
    val borderPx = borderWidth.toPx().coerceAtLeast(0f)
    val haloPx = haloWidth.toPx().coerceAtLeast(0f)
    val sheenPx = if (sheenOnEdge) 1.dp.toPx() else 0f
    val inset = borderPx / 2f
    val sheenInset = borderPx + sheenPx / 2f
    val outline = shape.createOutline(size, layoutDirection, this)
    val fillPath = Path().apply { addOutline(outline) }
    fun stroked(insetPx: Float, widthPx: Float): Path? {
        val shrink = insetPx * 2f
        if (widthPx <= 0f || size.width <= shrink || size.height <= shrink) return null
        val inner = Size(size.width - shrink, size.height - shrink)
        return Path().apply {
            addOutline(
                shape.insetBy(insetPx, size, this@drawWithCache)
                    .createOutline(inner, layoutDirection, this@drawWithCache),
            )
        }
    }
    val borderPath = if (border != null) stroked(inset, borderPx) else null
    val sheenPath = if (sheen != null) stroked(sheenInset, sheenPx) else null
    val haloPath = if (halo.alpha > 0f && haloPx > 0f) {
        val grown = Size(size.width + haloPx * 2f, size.height + haloPx * 2f)
        Path().apply {
            addOutline(shape.insetBy(-haloPx, size, this@drawWithCache).createOutline(grown, layoutDirection, this@drawWithCache))
        }
    } else {
        null
    }
    onDrawWithContent {
        if (haloPath != null) {
            translate(-haloPx, -haloPx) {
                drawPath(haloPath, halo)
            }
        }
        drawPath(fillPath, fill)
        if (!sheenOnEdge && sheen != null) clipPath(fillPath) { drawRect(sheen) }
        drawContent()
        if (sheenOnEdge && sheenPath != null && sheen != null) {
            translate(sheenInset, sheenInset) {
                drawPath(sheenPath, sheen, style = Stroke(width = sheenPx))
            }
        }
        if (borderPath != null && border != null) {
            translate(inset, inset) {
                drawPath(borderPath, border, style = Stroke(width = borderPx))
            }
        }
    }
}

private fun Shape.insetBy(insetPx: Float, bounds: Size, density: Density): Shape {
    val rounded = this as? RoundedCornerShape ?: return this
    fun CornerSize.shrink(): CornerSize {
        val px = (toPx(bounds, density) - insetPx).coerceAtLeast(0f)
        return CornerSize(with(density) { px.toDp() })
    }
    return RoundedCornerShape(
        topStart = rounded.topStart.shrink(),
        topEnd = rounded.topEnd.shrink(),
        bottomEnd = rounded.bottomEnd.shrink(),
        bottomStart = rounded.bottomStart.shrink(),
    )
}
