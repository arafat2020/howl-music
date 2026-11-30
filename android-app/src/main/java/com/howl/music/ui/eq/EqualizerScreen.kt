package com.howl.music.ui.eq

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.selection.toggleable
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.repeatOnLifecycle
import androidx.media3.common.util.UnstableApi
import com.howl.music.bridge.HowlEngine
import com.howl.music.media.PlaybackEqualizer
import com.howl.music.media.PlaybackOutputDiagnostics
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.components.HowlSlider
import com.howl.music.ui.theme.HowlSpacing
import kotlinx.coroutines.delay
import kotlin.math.pow
import kotlin.math.roundToInt

private val frequencyLabels = listOf(
    "31.25 Hz", "62.5 Hz", "125 Hz", "250 Hz", "500 Hz",
    "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz",
)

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
        contentPadding = androidx.compose.foundation.layout.PaddingValues(HowlSpacing.Screen),
        verticalArrangement = Arrangement.spacedBy(HowlSpacing.Medium),
    ) {
        item {
            Text("Equalizer", style = MaterialTheme.typography.displayMedium,
                modifier = Modifier.semantics { heading() })
        }
        item {
            val status = when {
                !state.connected -> "Playback equalizer unavailable"
                state.applying -> "Applying changes"
                settings.enabled -> "EQ enabled"
                else -> "EQ bypassed"
            }
            Row(
                modifier = Modifier.fillMaxWidth().heightIn(min = HowlSpacing.TouchTarget)
                    .toggleable(
                        value = settings.enabled,
                        enabled = state.connected,
                        role = Role.Switch,
                        onValueChange = model::setEnabled,
                    ),
                horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Medium),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(status, Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
                Switch(checked = settings.enabled, onCheckedChange = null, enabled = state.connected)
            }
            state.error?.let { Text(it, color = colors.error) }
        }
        item {
            GraphicResponse(
                settings = settings,
                streamRate = streamRate,
                applying = state.applying,
            )
        }
        item {
            Row(horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                HowlButton("Presets", { showPresets = true }, Modifier.weight(1f), enabled = state.connected)
                HowlButton("Save preset", { showSave = true }, Modifier.weight(1f),
                    enabled = state.connected && !state.saving, primary = false)
            }
        }
        item {
            HowlButton("Compare A/B", model::startComparison, Modifier.fillMaxWidth(),
                enabled = state.connected && !state.applying, primary = false)
        }
        item {
            GainSlider("Preamp", gains.preampDb, -24f..12f, state.connected) { model.setGain(null, it) }
        }
        items(frequencyLabels.size, key = { frequencyLabels[it] }) { index ->
            GainSlider(frequencyLabels[index], bands[index], -12f..12f, state.connected) {
                model.setGain(index, it)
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
    val displayGain = (value * 2f).roundToInt() / 2f
    val number = if (displayGain % 1f == 0f) displayGain.toInt().toString() else displayGain.toString()
    val formatted = if (displayGain > 0f) "+$number dB" else "$number dB"
    Column {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(label, style = MaterialTheme.typography.titleSmall)
            Text(formatted, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        HowlSlider(
            label = "$label gain",
            value = value,
            onValueChange = { preview = it },
            modifier = Modifier.fillMaxWidth().semantics { stateDescription = formatted },
            enabled = enabled,
            range = range,
            steps = ((range.endInclusive - range.start) * 2).toInt() - 1,
            onValueChangeFinished = {
                preview?.let(onCommit)
                preview = null
            },
        )
    }
}

@Composable
private fun GraphicResponse(settings: PlaybackEqualizer.Settings, streamRate: Int?, applying: Boolean) {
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
        applying -> "Pending changes · $rate Hz"
        !settings.enabled -> "Bypassed · 0 dB"
        streamRate == null -> "Preview · 48 kHz reference"
        else -> "$rate Hz stream · dB"
    }
    Column(verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
        Text("Frequency response", style = MaterialTheme.typography.titleSmall,
            modifier = Modifier.semantics { heading() })
        Text(if (levels == null) "Response unavailable" else status, style = MaterialTheme.typography.bodySmall,
            color = colors.onSurfaceVariant)
        if (levels != null) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.height(116.dp), verticalArrangement = Arrangement.SpaceBetween) {
                    Text("+$range", style = MaterialTheme.typography.labelSmall)
                    Text("0", style = MaterialTheme.typography.labelSmall)
                    Text("−$range", style = MaterialTheme.typography.labelSmall)
                }
                Canvas(Modifier.weight(1f).height(116.dp).padding(horizontal = HowlSpacing.Small)
                    .semantics { stateDescription = "$status, gain scale plus or minus $range dB" }) {
                    val zero = size.height / 2
                    val inset = 6.dp.toPx()
                    val path = Path()
                    drawLine(colors.outline, Offset(0f, zero), Offset(size.width, zero), 1.dp.toPx())
                    levels.forEachIndexed { index, gain ->
                        val x = size.width * index / levels.lastIndex
                        val y = zero - gain / range * (zero - inset)
                        if (index == 0) path.moveTo(x, y) else path.lineTo(x, y)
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
