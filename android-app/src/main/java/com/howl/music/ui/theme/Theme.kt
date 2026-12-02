package com.howl.music.ui.theme

import android.graphics.RenderEffect
import android.graphics.Shader
import android.os.Build
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asComposeRenderEffect
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.platform.LocalContext
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.howl.music.data.prefs.observeSystemMotion
import com.howl.music.data.prefs.readSystemMotion

@Composable
fun HowlTheme(
    dark: Boolean = true,
    reduceMotion: Boolean = false,
    content: @Composable () -> Unit,
) {
    val resolver = LocalContext.current.contentResolver
    val systemMotion by remember(resolver) { observeSystemMotion(resolver) }
        .collectAsStateWithLifecycle(initialValue = remember(resolver) { readSystemMotion(resolver) })
    val motion = when {
        !systemMotion -> MotionMode.Off
        reduceMotion -> MotionMode.Reduced
        else -> MotionMode.Full
    }
    MaterialTheme(
        colorScheme = if (dark) howlDarkColors else howlLightColors,
        typography = HowlTypography,
        shapes = HowlShapes,
    ) {
        CompositionLocalProvider(LocalMotionMode provides motion) {
            Surface(
                modifier = Modifier.fillMaxSize(),
                color = MaterialTheme.colorScheme.background,
                contentColor = MaterialTheme.colorScheme.onBackground,
            ) {
                Box(Modifier.fillMaxSize()) {
                    if (dark) Atmosphere()
                    Box(Modifier.fillMaxSize().safeDrawingPadding()) { content() }
                }
            }
        }
    }
}

@Composable
private fun Atmosphere() {
    val blur = remember {
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
            runCatching { RenderEffect.createBlurEffect(1f, 1f, Shader.TileMode.CLAMP) }.isSuccess
    }
    Box(
        Modifier.fillMaxSize().graphicsLayer {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S && blur) {
                renderEffect = RenderEffect.createBlurEffect(22f, 22f, Shader.TileMode.CLAMP)
                    .asComposeRenderEffect()
            }
        }.drawWithCache {
            val violet = Brush.radialGradient(
                colors = listOf(HowlPalette.VioletInk, HowlPalette.VioletInk.copy(alpha = 0f)),
                center = Offset(size.width * 0.22f, size.height * 0.08f),
                radius = maxOf(size.width, size.height * 0.62f),
            )
            val lime = Brush.radialGradient(
                colors = listOf(HowlPalette.Lime.copy(alpha = 0.12f), Color.Transparent),
                center = Offset(size.width * 0.92f, size.height * 0.16f),
                radius = size.width * 0.55f,
            )
            val warm = Brush.radialGradient(
                colors = listOf(HowlPalette.Orange.copy(alpha = 0.09f), Color.Transparent),
                center = Offset(size.width * 0.12f, size.height * 0.94f),
                radius = size.width * 0.72f,
            )
            val silk = Brush.radialGradient(
                colors = listOf(HowlPalette.PurpleSilk.copy(alpha = 0.16f), Color.Transparent),
                center = Offset(size.width * 0.55f, size.height * 0.42f),
                radius = size.width * 0.48f,
            )
            onDrawBehind {
                drawRect(violet)
                drawRect(lime)
                drawRect(warm)
                drawRect(silk)
            }
        },
    )
}
