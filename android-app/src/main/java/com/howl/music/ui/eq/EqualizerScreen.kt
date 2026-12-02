package com.howl.music.ui.eq

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.Orientation
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.draggable
import androidx.compose.foundation.gestures.rememberDraggableState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.ProgressBarRangeInfo
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.disabled
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.progressBarRangeInfo
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.setProgress
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.repeatOnLifecycle
import androidx.media3.common.util.UnstableApi
import com.howl.music.bridge.EqState
import com.howl.music.bridge.HowlEngine
import com.howl.music.media.PlaybackEqualizer
import com.howl.music.media.PlaybackOutputDiagnostics
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.components.HowlSlider
import com.howl.music.ui.theme.HowlGlass
import com.howl.music.ui.theme.HowlSpacing
import kotlinx.coroutines.delay
import kotlin.math.log10
import kotlin.math.pow
import kotlin.math.roundToInt

private val bandLabels = listOf("31", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k")
private val bandDescriptions = listOf(
    "31.25 Hz", "62.5 Hz", "125 Hz", "250 Hz", "500 Hz",
    "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz",
)
private val faderHeight = 96.dp
private const val minBandGain = -12f
private const val maxBandGain = 12f

private fun gainLabel(gain: Float): String {
    val rounded = (gain * 2f).roundToInt() / 2f
    val value = if (rounded % 1f == 0f) rounded.toInt().toString() else rounded.toString()
    return if (rounded > 0f) "+$value" else value
}

@UnstableApi
@Composable
internal fun EqualizerScreen(
    model: EqualizerViewModel,
    readOutputDiagnostics: suspend () -> PlaybackOutputDiagnostics?,
) {
    val state by model.state.collectAsStateWithLifecycle()
    val settings = state.settings
    val comparison = state.comparison
    DisposableEffect(model) {
        onDispose { model.endComparison() }
    }
    val gains = settings.gains
    val bands = remember(gains) { gains.bandsDb }
    var previewBand by remember(gains, state.connected) { mutableStateOf<Pair<Int, Float>?>(null) }
    val chartSettings = remember(settings, previewBand) {
        val preview = previewBand
        if (preview == null) settings else settings.copy(
            gains = EqState(gains.preampDb, gains.bandsDb.also { it[preview.first] = preview.second }),
        )
    }
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    val streamRate by produceState<Int?>(null, state.connected, lifecycle, readOutputDiagnostics) {
        value = null
        if (state.connected) {
            lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
                while (true) {
                    value = readOutputDiagnostics()?.streamRate?.takeIf { it > 40 }
                    delay(500)
                }
            }
        }
    }
    var showPresets by rememberSaveable { mutableStateOf(false) }
    var showSave by rememberSaveable { mutableStateOf(false) }
    var presetName by rememberSaveable { mutableStateOf("") }
    val colors = MaterialTheme.colorScheme
    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = PaddingValues(horizontal = HowlSpacing.Screen, vertical = HowlSpacing.Medium),
        verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
    ) {
        item {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.weight(1f)) {
                    Text("Equalizer", style = MaterialTheme.typography.displayMedium,
                        modifier = Modifier.semantics { heading() })
                    Text(
                        when {
                            !state.connected -> "Playback EQ unavailable"
                            state.applying -> "Applying changes"
                            settings.enabled -> "Graphic EQ · 10 bands"
                            else -> "EQ bypassed"
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = colors.onSurfaceVariant,
                    )
                }
                Switch(
                    checked = settings.enabled,
                    onCheckedChange = model::setEnabled,
                    enabled = state.connected,
                    modifier = Modifier.semantics { contentDescription = "Equalizer" },
                )
            }
            state.error?.let { Text(it, color = colors.error) }
        }
        item {
            HowlGlass(
                tint = colors.surface.copy(alpha = 0.88f),
                frost = true,
                elevation = 8.dp,
            ) {
                GraphicResponse(chartSettings, streamRate, state.applying, previewBand != null)
            }
        }
        item {
            Row(horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                HowlButton("Presets", { showPresets = true }, Modifier.weight(1f), enabled = state.connected)
                HowlButton("Compare A/B", model::startComparison, Modifier.weight(1f),
                    enabled = state.connected && settings.enabled && !state.applying, primary = false)
            }
        }
        items(2) { bank ->
            HowlGlass(
                tint = colors.surface.copy(alpha = 0.86f),
                frost = true,
                elevation = 8.dp,
            ) {
                Column(
                    Modifier.fillMaxWidth().padding(HowlSpacing.Small),
                    verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                ) {
                    Text(if (bank == 0) "Bass & low mids" else "Mids & treble",
                        style = MaterialTheme.typography.titleSmall,
                        modifier = Modifier.padding(horizontal = HowlSpacing.Small).semantics { heading() })
                    Row(Modifier.fillMaxWidth()) {
                        for (index in bank * 5 until bank * 5 + 5) {
                            BandFader(
                                label = bandLabels[index],
                                description = bandDescriptions[index],
                                gain = bands[index],
                                enabled = state.connected,
                                modifier = Modifier.weight(1f),
                                onPreview = { value -> previewBand = value?.let { index to it } },
                                onCommit = { model.setGain(index, it) },
                            )
                        }
                    }
                }
            }
        }
        item {
            HowlGlass(
                tint = colors.surface.copy(alpha = 0.8f),
                frost = true,
                elevation = 6.dp,
            ) {
                Column(
                    Modifier.fillMaxWidth().padding(HowlSpacing.Medium),
                    verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                ) {
                    GainSlider("Preamp", gains.preampDb, -24f..12f, state.connected) { model.setGain(null, it) }
                    HorizontalDivider(color = colors.outlineVariant.copy(alpha = 0.65f))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    ) {
                        HowlButton("Reset to Flat", { model.applyPreset(flatPreset.gains) },
                            Modifier.weight(1f), enabled = state.connected, primary = false)
                        HowlButton("Save preset", { showSave = true }, Modifier.weight(1f),
                            enabled = state.connected && !state.saving)
                    }
                }
            }
        }
    }
    if (showPresets || comparison != null) {
        val saved by model.presets.collectAsStateWithLifecycle(initialValue = emptyList())
        val choices = listeningPresets + saved.map { ListeningPreset(it.name, it.state) }
        val close: () -> Unit = {
            if (comparison != null) model.endComparison() else showPresets = false
        }
        AlertDialog(
            onDismissRequest = close,
            title = { Text(if (comparison == null) "Presets" else "Compare A/B") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                    if (comparison != null) {
                        Row(horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                            for (slot in ComparisonSlot.entries) {
                                val preset = if (slot == ComparisonSlot.A) comparison.a else comparison.b
                                FilterChip(
                                    selected = comparison.active == slot,
                                    onClick = { model.compare(slot) },
                                    label = { Text("${slot.name} · ${preset.name}", maxLines = 2) },
                                    modifier = Modifier.weight(1f),
                                    enabled = state.connected,
                                )
                            }
                        }
                        Text("Choose a preset for slot ${comparison.active.name}.")
                        Text("Loudness matching unavailable.", style = MaterialTheme.typography.bodySmall,
                            color = colors.onSurfaceVariant)
                        state.error?.let { Text(it, color = colors.error) }
                    }
                    LazyColumn(Modifier.heightIn(max = 270.dp),
                        verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                        items(choices) { preset ->
                            HowlButton(preset.name, {
                                if (comparison != null) {
                                    model.assignComparisonPreset(preset)
                                } else {
                                    model.applyPreset(preset.gains)
                                    showPresets = false
                                }
                            }, Modifier.fillMaxWidth(), enabled = state.connected, primary = false)
                        }
                    }
                }
            },
            confirmButton = {
                HowlButton(if (comparison == null) "Close" else "End comparison", close, primary = false)
            },
        )
    }
    if (showSave) {
        AlertDialog(
            onDismissRequest = { if (!state.saving) showSave = false },
            title = { Text("Save preset") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                    OutlinedTextField(
                        value = presetName,
                        onValueChange = { presetName = it },
                        label = { Text("Preset name") },
                        enabled = !state.saving,
                        singleLine = true,
                    )
                    state.error?.let { Text(it, color = colors.error) }
                }
            },
            confirmButton = {
                HowlButton("Save", {
                    model.savePreset(presetName) {
                        presetName = ""
                        showSave = false
                    }
                }, enabled = state.connected && !state.saving && presetName.isNotBlank())
            },
            dismissButton = { HowlButton("Cancel", { showSave = false }, enabled = !state.saving, primary = false) },
        )
    }
}

@Composable
private fun GainSlider(label: String, gain: Float, range: ClosedFloatingPointRange<Float>,
                       enabled: Boolean, onCommit: (Float) -> Unit) {
    var preview by remember(gain, enabled) { mutableStateOf<Float?>(null) }
    val value = preview ?: gain
    val formatted = "${gainLabel(value)} dB"
    Column {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(label, style = MaterialTheme.typography.titleSmall)
            Surface(
                shape = MaterialTheme.shapes.extraSmall,
                color = MaterialTheme.colorScheme.primaryContainer,
                contentColor = MaterialTheme.colorScheme.onPrimaryContainer,
            ) {
                Text(formatted, Modifier.padding(horizontal = 8.dp, vertical = 3.dp),
                    style = MaterialTheme.typography.labelMedium)
            }
        }
        HowlSlider(
            label = "$label gain",
            value = value,
            onValueChange = { preview = it },
            modifier = Modifier.fillMaxWidth().semantics { stateDescription = formatted },
            enabled = enabled,
            range = range,
            steps = ((range.endInclusive - range.start) * 2).toInt() - 1,
            reference = 0f,
            onValueChangeFinished = {
                preview?.let(onCommit)
                preview = null
            },
        )
    }
}

@Composable
private fun BandFader(
    label: String,
    description: String,
    gain: Float,
    enabled: Boolean,
    modifier: Modifier,
    onPreview: (Float?) -> Unit,
    onCommit: (Float) -> Unit,
) {
    val colors = MaterialTheme.colorScheme
    val density = LocalDensity.current
    val height = with(density) { faderHeight.toPx() }
    val inset = with(density) { 8.dp.toPx() }
    val span = height - 2 * inset
    val dbRange = maxBandGain - minBandGain
    val currentCommit by rememberUpdatedState(onCommit)
    var dragGain by remember { mutableStateOf<Float?>(null) }
    val shown = dragGain?.let { (it * 2).roundToInt() / 2f } ?: gain
    val drag = rememberDraggableState { delta ->
        val value = ((dragGain ?: gain) - delta / span * dbRange).coerceIn(minBandGain, maxBandGain)
        dragGain = value
        onPreview((value * 2).roundToInt() / 2f)
    }

    Column(modifier, horizontalAlignment = Alignment.CenterHorizontally) {
        Text("${gainLabel(shown)} dB", style = MaterialTheme.typography.labelSmall,
            color = if (shown != 0f && enabled) colors.primary else colors.onSurfaceVariant,
            maxLines = 1)
        Canvas(
            Modifier.fillMaxWidth().height(faderHeight)
                .semantics {
                    contentDescription = "$description gain"
                    stateDescription = "${gainLabel(shown)} dB"
                    progressBarRangeInfo = ProgressBarRangeInfo(shown, minBandGain..maxBandGain, 47)
                    if (enabled) {
                        setProgress { requested ->
                            if (!requested.isFinite()) false else {
                                currentCommit(requested.coerceIn(minBandGain, maxBandGain))
                                true
                            }
                        }
                    } else disabled()
                }
                .onKeyEvent {
                    val change = when (it.key) {
                        Key.DirectionUp, Key.DirectionRight -> 0.5f
                        Key.DirectionDown, Key.DirectionLeft -> -0.5f
                        else -> return@onKeyEvent false
                    }
                    if (!enabled || it.type != KeyEventType.KeyDown) return@onKeyEvent false
                    currentCommit((gain + change).coerceIn(minBandGain, maxBandGain))
                    true
                }
                .focusable(enabled)
                .draggable(
                    state = drag,
                    orientation = Orientation.Vertical,
                    enabled = enabled,
                    onDragStarted = { dragGain = gain },
                    onDragStopped = {
                        val value = dragGain
                        dragGain = null
                        onPreview(null)
                        if (value != null) currentCommit((value * 2).roundToInt() / 2f)
                    },
                )
                .pointerInput(enabled, inset, span) {
                    if (enabled) detectTapGestures(
                        onDoubleTap = { currentCommit(0f) },
                        onTap = { point ->
                            val fraction = ((point.y - inset) / span).coerceIn(0f, 1f)
                            val value = maxBandGain - dbRange * fraction
                            currentCommit((value * 2).roundToInt() / 2f)
                        },
                    )
                },
        ) {
            val x = center.x
            val y = inset + (maxBandGain - shown) / dbRange * span
            val track = if (enabled) colors.outlineVariant else colors.onSurface.copy(alpha = 0.15f)
            val accent = if (enabled) colors.primary else colors.onSurface.copy(alpha = 0.38f)
            drawLine(track, Offset(x, inset), Offset(x, size.height - inset), 4.dp.toPx(), StrokeCap.Round)
            drawLine(track, Offset(x - 9.dp.toPx(), center.y), Offset(x + 9.dp.toPx(), center.y), 1.dp.toPx())
            if (shown != 0f) {
                drawLine(accent, Offset(x, center.y), Offset(x, y), 4.dp.toPx(), StrokeCap.Round)
            }
            drawLine(accent, Offset(x - 8.dp.toPx(), y), Offset(x + 8.dp.toPx(), y),
                4.dp.toPx(), StrokeCap.Round)
        }
        Text(label, style = MaterialTheme.typography.labelMedium, maxLines = 1)
    }
}

@Composable
private fun GraphicResponse(
    settings: PlaybackEqualizer.Settings,
    streamRate: Int?,
    applying: Boolean,
    previewing: Boolean,
) {
    val colors = MaterialTheme.colorScheme
    val rate = streamRate ?: 48_000
    val maxFrequency = minOf(20_000f, rate / 2f)
    val levels = remember(settings.gains, settings.enabled, rate) {
        val frequencies = FloatArray(121) { index -> 20f * (maxFrequency / 20f).pow(index / 120f) }
        frequencies[frequencies.lastIndex] = maxFrequency
        if (settings.enabled) HowlEngine.graphicEqResponse(settings.gains, rate, frequencies)
        else FloatArray(frequencies.size)
    }
    val extent = maxOf(12f, levels?.maxOfOrNull { kotlin.math.abs(it) } ?: 0f)
    val range = (kotlin.math.ceil(extent / 6f) * 6f).roundToInt()
    val maximumLabel = if (maxFrequency == 20_000f) "20 kHz" else "${maxFrequency.toInt()} Hz"
    val status = when {
        !settings.enabled -> "Bypassed · 0 dB"
        previewing -> "Band preview · $rate Hz"
        applying -> "Pending changes · $rate Hz"
        streamRate == null -> "Preview · 48 kHz reference"
        else -> "$rate Hz stream · dB"
    }
    Column(
        Modifier.fillMaxWidth().padding(HowlSpacing.Medium),
        verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
    ) {
        Text("Frequency response", style = MaterialTheme.typography.titleSmall,
            modifier = Modifier.semantics { heading() })
        Text(if (levels == null) "Response unavailable" else status, style = MaterialTheme.typography.bodySmall,
            color = colors.onSurfaceVariant)
        if (levels != null) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.height(100.dp), verticalArrangement = Arrangement.SpaceBetween) {
                    Text("+$range", style = MaterialTheme.typography.labelSmall)
                    Text("0", style = MaterialTheme.typography.labelSmall)
                    Text("−$range", style = MaterialTheme.typography.labelSmall)
                }
                Canvas(Modifier.weight(1f).height(100.dp).padding(horizontal = HowlSpacing.Small)
                    .semantics { stateDescription = "$status, gain scale plus or minus $range dB" }) {
                    val zero = size.height / 2
                    val inset = 6.dp.toPx()
                    val path = Path()
                    val grid = colors.outlineVariant
                    drawLine(colors.outline, Offset(0f, zero), Offset(size.width, zero), 1.dp.toPx())
                    for (frequency in listOf(50f, 100f, 250f, 500f, 1_000f, 2_500f, 5_000f, 10_000f)) {
                        if (frequency >= maxFrequency) break
                        val x = size.width * log10(frequency / 20f) / log10(maxFrequency / 20f)
                        drawLine(grid, Offset(x, inset), Offset(x, size.height - inset), 1.dp.toPx())
                    }
                    levels.forEachIndexed { index, gain ->
                        val x = size.width * index / levels.lastIndex
                        val y = zero - gain / range * (zero - inset)
                        if (index == 0) path.moveTo(x, y) else path.lineTo(x, y)
                    }
                    if (settings.enabled) {
                        val fill = Path().apply {
                            addPath(path)
                            lineTo(size.width, zero)
                            lineTo(0f, zero)
                            close()
                        }
                        drawPath(fill, Brush.verticalGradient(
                            listOf(colors.primary.copy(alpha = 0.28f), colors.primary.copy(alpha = 0.04f)),
                        ))
                    }
                    drawPath(path, if (settings.enabled) colors.primary else colors.outline,
                        style = Stroke(2.dp.toPx()))
                }
            }
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Text("20 Hz", style = MaterialTheme.typography.labelSmall)
                Text(maximumLabel, style = MaterialTheme.typography.labelSmall)
            }
        }
    }
}
