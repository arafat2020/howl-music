package com.howl.music.ui.eq

import com.howl.music.bridge.EqState

internal data class ListeningPreset(val name: String, val gains: EqState)

internal val flatPreset = ListeningPreset("Flat", EqState())

// Graphic EQ bands are ordered from 31.25 Hz to 16 kHz.
internal val listeningPresets = listOf(
    flatPreset,
    ListeningPreset("Warmth", EqState(-3f,
        floatArrayOf(0f, 0.5f, 2f, 1.5f, 0.5f, 0f, -0.5f, -1f, -1f, -0.5f))),
    ListeningPreset("Vocal presence", EqState(-3f,
        floatArrayOf(-1f, -1f, -0.5f, -1f, 0f, 1f, 2f, 1f, 0f, 0f))),
    ListeningPreset("Bass definition", EqState(-3f,
        floatArrayOf(-0.5f, 2f, 1.5f, -1f, -1f, 0f, 0f, 0f, 0f, 0f))),
)
