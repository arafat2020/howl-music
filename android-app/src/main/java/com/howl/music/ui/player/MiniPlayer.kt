package com.howl.music.ui.player

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import com.howl.music.ui.components.AlbumArt
import com.howl.music.ui.components.HowlIconButton
import com.howl.music.ui.theme.HowlGlass
import com.howl.music.ui.theme.HowlSpacing
import kotlinx.coroutines.delay

internal data class PlaybackUiState(
    val mediaId: String? = null,
    val artist: String? = null,
    val durationMs: Long = 0,
    val hasPreviousTrack: Boolean = false,
    val hasNextTrack: Boolean = false,
    val canSkipBack: Boolean = false,
    val canSkipForward: Boolean = false,
    val title: String? = null,
    val artworkTrackUri: String? = null,
    val status: String = "Connecting to playback service",
    val playRequested: Boolean = false,
    val canToggle: Boolean = false,
    val canSeek: Boolean = false,
    val isPlaying: Boolean = false,
    val positionMs: Long = 0,
    val repeatMode: RepeatUiMode = RepeatUiMode.Off,
    val shuffleEnabled: Boolean = false,
    val canSetRepeat: Boolean = false,
    val canSetShuffle: Boolean = false,
    val upcomingCount: Int = 0,
)

@Composable
internal fun MiniPlayer(
    playback: PlaybackUiState,
    readPositionMs: () -> Long,
    onToggle: () -> Unit,
    onSkipForward: () -> Unit,
    onExpand: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = MaterialTheme.colorScheme
    val subtitle = when {
        playback.status !in listOf("Playing", "Paused", "Idle", "Ended", "Loading track") &&
            playback.mediaId != null -> playback.status
        !playback.artist.isNullOrBlank() -> playback.artist
        playback.upcomingCount > 0 -> "${playback.upcomingCount} up next"
        else -> playback.status
    }
    val bar = HowlSpacing.TouchTarget + HowlSpacing.Small
    HowlGlass(
        modifier = modifier.fillMaxWidth().height(bar),
        shape = CircleShape,
        tint = colors.surface.copy(alpha = 0.82f),
        frost = true,
        elevation = 0.dp,
    ) {
        Box(Modifier.fillMaxSize()) {
            MiniProgress(playback, readPositionMs, Modifier.align(Alignment.TopCenter))
            BoxWithConstraints(
                Modifier.fillMaxSize().padding(start = HowlSpacing.Small, end = HowlSpacing.ExtraSmall),
            ) {
                val showSkip = playback.canSkipForward && maxWidth >= 290.dp &&
                    LocalDensity.current.fontScale < 1.4f
                Row(
                    modifier = Modifier.fillMaxSize(),
                    horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Row(
                        modifier = Modifier.weight(1f).heightIn(min = HowlSpacing.TouchTarget)
                            .clickable(role = Role.Button, onClickLabel = "Open Now Playing", onClick = onExpand),
                        horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        AlbumArt(
                            playback.artworkTrackUri,
                            36.dp,
                            Modifier.clip(MaterialTheme.shapes.small),
                        )
                        Column(Modifier.weight(1f)) {
                            Text(
                                playback.title ?: "Nothing playing",
                                style = MaterialTheme.typography.titleMedium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Text(
                                if (playback.isPlaying && subtitle == playback.artist) "Playing · $subtitle" else subtitle,
                                style = MaterialTheme.typography.bodySmall,
                                color = if (playback.isPlaying) colors.primary else colors.onSurfaceVariant,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                    if (showSkip) {
                        HowlIconButton(
                            label = if (playback.hasNextTrack) "Next track" else "Skip forward 15 seconds",
                            onClick = onSkipForward,
                            enabled = playback.canSkipForward,
                        ) {
                            if (playback.hasNextTrack) SkipForwardGlyph() else SeekForwardGlyph()
                        }
                    }
                    HowlIconButton(
                        label = if (playback.playRequested) "Pause" else "Play",
                        onClick = onToggle,
                        enabled = playback.canToggle,
                        primary = true,
                        shape = CircleShape,
                    ) {
                        PlayPauseGlyph(playback.playRequested)
                    }
                }
            }
        }
    }
}

@Composable
private fun MiniProgress(
    playback: PlaybackUiState,
    readPositionMs: () -> Long,
    modifier: Modifier = Modifier,
) {
    val owner = LocalLifecycleOwner.current
    val readPosition by rememberUpdatedState(readPositionMs)
    val position by produceState(playback.positionMs, playback.mediaId, playback.isPlaying, owner) {
        value = playback.positionMs
        if (playback.isPlaying) {
            owner.lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
                while (true) {
                    value = readPosition()
                    delay(500)
                }
            }
        }
    }
    val duration = playback.durationMs
    if (duration <= 0) return
    val colors = MaterialTheme.colorScheme
    val fraction = (position.toFloat() / duration).coerceIn(0f, 1f)
    val active = playback.canSeek || playback.isPlaying
    val ink = if (active) colors.primary else colors.outline
    Box(
        modifier.fillMaxWidth().height(10.dp).padding(
            start = HowlSpacing.Medium, top = HowlSpacing.ExtraSmall, end = HowlSpacing.Medium,
        ),
    ) {
        Box(
            Modifier.align(Alignment.CenterStart).fillMaxWidth().height(4.dp)
                .clip(CircleShape)
                .background(colors.outlineVariant.copy(alpha = 0.55f)),
        )
        if (fraction > 0f) {
            Box(
                Modifier.align(Alignment.CenterStart).fillMaxWidth(fraction).height(4.dp)
                    .clip(CircleShape)
                    .background(
                        Brush.horizontalGradient(listOf(ink.copy(alpha = 0.72f), ink)),
                    ),
            )
            Box(Modifier.align(Alignment.CenterStart).fillMaxWidth(fraction).height(4.dp)) {
                Box(
                    Modifier.align(Alignment.CenterEnd).size(8.dp)
                        .background(ink, CircleShape),
                )
            }
        }
    }
}
