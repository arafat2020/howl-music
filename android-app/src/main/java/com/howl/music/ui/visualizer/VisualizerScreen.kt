package com.howl.music.ui.visualizer

import android.graphics.Bitmap
import android.graphics.drawable.BitmapDrawable
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.FilterChip
import androidx.compose.material3.FilterChipDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import coil.request.SuccessResult
import com.howl.music.R
import com.howl.music.bridge.AnalysisSnapshot
import com.howl.music.data.artwork.ArtworkRepository
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.components.HowlIconButton
import com.howl.music.ui.player.BackGlyph
import com.howl.music.ui.player.PlaybackUiState
import com.howl.music.ui.theme.HowlGlass
import com.howl.music.ui.theme.HowlPalette
import com.howl.music.ui.theme.HowlSpacing
import com.howl.music.ui.theme.HowlTheme
import com.howl.music.ui.theme.LocalMotionMode
import com.howl.music.ui.theme.MotionMode
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import kotlin.math.cos
import kotlin.math.log10
import kotlin.math.roundToInt
import kotlin.math.sin

private enum class Style { Pulse, Levels }

private data class VisualizerLevels(val peak: Float = 0f, val rms: Float = 0f)

@Composable
internal fun VisualizerScreen(
    playback: PlaybackUiState,
    readAnalysis: suspend () -> AnalysisSnapshot,
    onToggle: () -> Unit,
    onBack: () -> Unit,
) {
    val reducedMotion = LocalMotionMode.current != MotionMode.Full
    val live = playback.isPlaying && !reducedMotion
    val owner = LocalLifecycleOwner.current
    val read by rememberUpdatedState(readAnalysis)
    val levels by produceState(VisualizerLevels(), live, playback.mediaId, owner) {
        value = VisualizerLevels()
        if (live) {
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
    VisualizerBody(
        playback = playback,
        palette = rememberTrackRing(playback.artworkTrackUri),
        levels = if (live) levels else VisualizerLevels(0.18f, 0.34f),
        live = live,
        reducedMotion = reducedMotion,
        onToggle = onToggle,
        onBack = onBack,
    )
}

@Composable
private fun rememberTrackRing(trackUri: String?): RingPalette {
    val context = LocalContext.current.applicationContext
    var target by remember { mutableStateOf(ThemeRings) }
    LaunchedEffect(trackUri) {
        target = withContext(Dispatchers.IO) {
            if (trackUri.isNullOrBlank()) return@withContext ThemeRings
            runCatching {
                val request = ArtworkRepository.request(context, trackUri, 128) ?: return@runCatching ThemeRings
                val result = ArtworkRepository.imageLoader(context).execute(request)
                val bitmap = (result as? SuccessResult)?.drawable.let { it as? BitmapDrawable }?.bitmap
                    ?: return@runCatching ThemeRings
                bitmap.ringPalette() ?: ThemeRings
            }.getOrDefault(ThemeRings)
        }
    }
    val spec = if (LocalMotionMode.current == MotionMode.Full) tween<Color>(680) else snap()
    val glow by animateColorAsState(target.glow, spec, label = "Ring glow")
    val mid by animateColorAsState(target.mid, spec, label = "Ring body")
    val edge by animateColorAsState(target.edge, spec, label = "Ring edge")
    return RingPalette(glow, mid, edge)
}

@Composable
private fun VisualizerBody(
    playback: PlaybackUiState,
    palette: RingPalette,
    levels: VisualizerLevels,
    live: Boolean,
    reducedMotion: Boolean,
    onToggle: () -> Unit,
    onBack: () -> Unit,
) {
    var style by rememberSaveable { mutableStateOf(Style.Pulse) }
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val visualHeight = (maxHeight * 0.62f).coerceIn(240.dp, 560.dp)
        val colors = MaterialTheme.colorScheme
        Column(
            modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState())
                .padding(horizontal = HowlSpacing.Screen, vertical = HowlSpacing.Small),
            verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
        ) {
            Row(
                Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                HowlIconButton("Back", onBack) { BackGlyph() }
                Text(
                    "Visualizer",
                    style = MaterialTheme.typography.titleLarge,
                    modifier = Modifier.semantics { heading() },
                )
            }
            HowlGlass(
                modifier = Modifier.fillMaxWidth().height(visualHeight),
                shape = MaterialTheme.shapes.extraLarge,
                tint = colors.surface.copy(alpha = 0.42f),
                elevation = 8.dp,
            ) {
                if (style == Style.Pulse) {
                    WolfRing(palette, levels, live, Modifier.fillMaxSize())
                } else {
                    LevelBars(palette, levels, Modifier.fillMaxSize())
                }
            }
            Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(
                    playback.title ?: "Nothing playing",
                    style = MaterialTheme.typography.titleLarge,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                playback.artist?.takeIf { it.isNotBlank() }?.let {
                    Text(it, color = colors.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
                if (reducedMotion) {
                    Text("Reduced motion", color = colors.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
                } else if (!playback.isPlaying) {
                    Text(playback.status, color = colors.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
                }
            }
            HowlGlass(
                modifier = Modifier.fillMaxWidth(),
                shape = MaterialTheme.shapes.extraLarge,
                tint = colors.surface.copy(alpha = 0.78f),
                frost = true,
            ) {
                Row(
                    Modifier.fillMaxWidth().selectableGroup().padding(HowlSpacing.ExtraSmall),
                    horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Style.entries.forEach { choice ->
                        val selected = style == choice
                        FilterChip(
                            selected = selected,
                            onClick = { style = choice },
                            label = { Text(choice.name) },
                            shape = CircleShape,
                            colors = FilterChipDefaults.filterChipColors(
                                containerColor = Color.Transparent,
                                labelColor = colors.onSurfaceVariant,
                                selectedContainerColor = colors.primaryContainer,
                                selectedLabelColor = colors.onPrimaryContainer,
                            ),
                            border = FilterChipDefaults.filterChipBorder(
                                enabled = true,
                                selected = selected,
                                borderColor = colors.outlineVariant.copy(alpha = 0.7f),
                                selectedBorderColor = colors.primary.copy(alpha = 0.45f),
                            ),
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
private fun WolfRing(
    palette: RingPalette,
    levels: VisualizerLevels,
    live: Boolean,
    modifier: Modifier,
) {
    val colors = MaterialTheme.colorScheme
    val energy by animateFloatAsState(
        levels.rms,
        if (live) tween(140) else snap(),
        label = "Ring energy",
    )
    val kick by animateFloatAsState(
        levels.peak,
        if (live) tween(90) else snap(),
        label = "Ring kick",
    )
    val spin = if (live) spinningRing() else -16f
    Box(modifier, contentAlignment = Alignment.Center) {
        Canvas(Modifier.fillMaxSize().clearAndSetSemantics {}) {
            drawGlassRing(
                spin = spin,
                energy = energy,
                kick = kick,
                glow = palette.glow,
                mid = palette.mid,
                edge = palette.edge,
                shadow = colors.surfaceContainerLowest,
                sheen = HowlPalette.Neutral,
            )
        }
        Image(
            painter = painterResource(R.drawable.howl_wolf_splash),
            contentDescription = "Howl",
            contentScale = ContentScale.Fit,
            modifier = Modifier.fillMaxSize(0.34f),
        )
    }
}

@Composable
private fun spinningRing(): Float {
    val transition = rememberInfiniteTransition(label = "Wolf ring")
    val angle by transition.animateFloat(
        initialValue = -16f,
        targetValue = 344f,
        animationSpec = infiniteRepeatable(tween(durationMillis = 28_000, easing = LinearEasing)),
        label = "Wolf ring angle",
    )
    return angle
}

private fun DrawScope.drawGlassRing(
    spin: Float,
    energy: Float,
    kick: Float,
    glow: Color,
    mid: Color,
    edge: Color,
    shadow: Color,
    sheen: Color,
) {
    val unit = size.minDimension
    val origin = center
    drawOval(
        shadow.copy(alpha = 0.55f),
        topLeft = Offset(origin.x - unit * 0.32f, origin.y + unit * 0.20f),
        size = Size(unit * 0.64f, unit * 0.09f),
    )
    val halo = unit * (0.42f + kick * 0.08f)
    drawCircle(
        Brush.radialGradient(
            listOf(glow.copy(alpha = 0.07f + kick * 0.16f), Color.Transparent),
            center = origin,
            radius = halo,
        ),
        radius = halo,
        center = origin,
    )
    rotate(spin, origin) {
        for (ring in 0..2) {
            val spread = ring / 2f
            val ink = when (ring) {
                0 -> mid
                1 -> glow
                else -> edge
            }
            val xRadius = unit * (0.24f + spread * 0.11f + kick * 0.018f)
            val yRadius = xRadius * (0.36f + spread * 0.06f + energy * 0.05f)
            val ringOrigin = origin + Offset(0f, unit * spread * 0.018f)
            val topLeft = ringOrigin - Offset(xRadius, yRadius)
            val bounds = Size(xRadius * 2f, yRadius * 2f)
            val weight = unit * (0.010f + spread * 0.004f + energy * 0.003f)
            drawOval(ink.copy(alpha = 0.22f), topLeft, bounds, style = Stroke(weight * 2.4f))
            drawArc(
                shadow.copy(alpha = 0.78f),
                startAngle = 18f,
                sweepAngle = 148f,
                useCenter = false,
                topLeft = topLeft + Offset(0f, weight * 0.8f),
                size = bounds,
                style = Stroke(weight * 1.35f, cap = StrokeCap.Round),
            )
            val highlight = lerp(ink, sheen, 0.62f)
            drawArc(
                highlight.copy(alpha = 0.78f + kick * 0.2f),
                startAngle = 206f,
                sweepAngle = 112f,
                useCenter = false,
                topLeft = topLeft,
                size = bounds,
                style = Stroke(weight * 1.05f, cap = StrokeCap.Round),
            )
            val angle = ring * 2.05f + kick * 0.8f
            val bead = ringOrigin + Offset(
                (xRadius * cos(angle)).toFloat(),
                (yRadius * sin(angle)).toFloat(),
            )
            drawCircle(ink.copy(alpha = 0.22f), weight * 2.1f, bead)
            drawCircle(highlight, weight * 0.72f, bead)
        }
    }
    val well = unit * 0.2f
    drawCircle(shadow.copy(alpha = 0.78f), well, origin)
    drawCircle(
        Brush.radialGradient(
            listOf(sheen.copy(alpha = 0.16f), Color.Transparent),
            center = origin - Offset(well * 0.28f, well * 0.34f),
            radius = well * 1.2f,
        ),
        radius = well,
        center = origin,
    )
}

@Composable
private fun LevelBars(palette: RingPalette, levels: VisualizerLevels, modifier: Modifier) {
    val track = MaterialTheme.colorScheme.outlineVariant
    Canvas(modifier.clip(MaterialTheme.shapes.extraLarge)) {
        val width = size.width * 0.78f
        val height = size.minDimension * 0.07f
        val left = (size.width - width) / 2
        val shape = CornerRadius(height)
        val peakTop = Offset(left, center.y - height * 1.35f)
        val rmsTop = Offset(left, center.y + height * 0.45f)
        drawRoundRect(track, peakTop, Size(width, height), shape)
        drawRoundRect(track, rmsTop, Size(width, height), shape)
        val peakSize = Size(width * levels.peak, height)
        val rmsSize = Size(width * levels.rms, height)
        drawRoundRect(palette.glow, peakTop, peakSize, shape)
        drawRoundRect(palette.mid, rmsTop, rmsSize, shape)
        val sheen = HowlPalette.Neutral.copy(alpha = 0.28f)
        drawRoundRect(sheen, peakTop, Size(peakSize.width, height * 0.42f), CornerRadius(height))
        drawRoundRect(sheen, rmsTop, Size(rmsSize.width, height * 0.42f), CornerRadius(height))
    }
}

private fun smooth(previous: Float, next: Float): Float =
    previous + (next - previous) * if (next > previous) 0.55f else 0.2f

private fun displayLevel(level: Float): Float {
    if (level <= 0f) return 0f
    val fraction = ((20f * log10(level) + 48f) / 48f).coerceIn(0f, 1f)
    return (fraction * 64f).roundToInt() / 64f
}

private fun previewPlayback(playing: Boolean) = PlaybackUiState(
    mediaId = "preview",
    artist = "Nova Kite",
    title = "Midnight Circuit",
    status = if (playing) "Playing" else "Paused",
    playRequested = playing,
    canToggle = true,
    isPlaying = playing,
)

private fun coverPalette(): RingPalette {
    val bitmap = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888)
    val canvas = android.graphics.Canvas(bitmap)
    val paint = android.graphics.Paint()
    paint.color = 0xFF143A86.toInt()
    canvas.drawRect(0f, 0f, 32f, 32f, paint)
    paint.color = 0xFFE23B6A.toInt()
    canvas.drawRect(0f, 0f, 20f, 20f, paint)
    paint.color = 0xFFF2C14E.toInt()
    canvas.drawRect(16f, 16f, 32f, 32f, paint)
    val ring = bitmap.ringPalette() ?: ThemeRings
    bitmap.recycle()
    return ring
}

@Preview(name = "Visualizer artwork", widthDp = 393, heightDp = 780)
@Composable
internal fun VisualizerArtworkPreview() {
    HowlTheme {
        VisualizerBody(
            playback = previewPlayback(playing = true),
            palette = remember { coverPalette() },
            levels = VisualizerLevels(peak = 0.78f, rms = 0.52f),
            live = true,
            reducedMotion = false,
            onToggle = {},
            onBack = {},
        )
    }
}

@Preview(name = "Visualizer theme", widthDp = 393, heightDp = 780)
@Composable
internal fun VisualizerThemePreview() {
    HowlTheme {
        VisualizerBody(
            playback = previewPlayback(playing = true),
            palette = ThemeRings,
            levels = VisualizerLevels(peak = 0.62f, rms = 0.4f),
            live = true,
            reducedMotion = false,
            onToggle = {},
            onBack = {},
        )
    }
}

@Preview(name = "Visualizer paused", widthDp = 393, heightDp = 780)
@Composable
internal fun VisualizerPausedPreview() {
    HowlTheme {
        VisualizerBody(
            playback = previewPlayback(playing = false),
            palette = remember { coverPalette() },
            levels = VisualizerLevels(peak = 0.18f, rms = 0.34f),
            live = false,
            reducedMotion = false,
            onToggle = {},
            onBack = {},
        )
    }
}
