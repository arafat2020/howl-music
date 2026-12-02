#pragma once

#include "howl/dsp/parametric_filter.h"

#include <array>
#include <cstddef>
#include <numbers>

namespace howl {

inline constexpr std::size_t kEqBandCount = 10;

enum class EqMode { Graphic, Parametric };

/**
 * Legacy graphic snapshot: preamp plus ten band gains.
 * Members are deliberately not defaulted here so EqState stays trivial.
 * Value-initialization (EqState{}) is still all zeros, which is flat.
 */
struct EqState {
    float preampDb;
    std::array<float, kEqBandCount> bandsDb;
};

/**
 * One place for the EQ defaults and the legal ranges.
 * DspSettings is this struct. The audio graph still reads these fields.
 * Changing a default here changes a fresh graph; it does not change the
 * coefficient math.
 */
struct EqParams : EqState {
    EqMode mode = EqMode::Graphic;
    // Opt-in. False keeps the untrimmed graph the diagnosis lock measures.
    // Engine::applyEqState and the engine preamp/band setters set it true,
    // which is the path the Android screen plays.
    bool autoHeadroom = false;
    std::array<ParametricBand, kEqBandCount> parametricBands{};
    unsigned parametricBandCount = 0;

    static constexpr float kPreampDefaultDb = 0.0f;
    static constexpr float kPreampMinDb = -24.0f;
    static constexpr float kPreampMaxDb = 12.0f;
    static constexpr float kBandDefaultDb = 0.0f;
    static constexpr float kBandMinDb = -12.0f;
    static constexpr float kBandMaxDb = 12.0f;
    static constexpr double kFrequencyMinHz = 20.0;
    static constexpr double kFrequencyMaxHz = 22000.0;
    static constexpr double kQMin = 0.3;
    static constexpr double kQMax = 10.0;
    static constexpr double kQDefault = 0.7071067811865476;
    // Octave graphic bands use a fixed Q of sqrt(2), not kQDefault.
    static constexpr double kGraphicQ = std::numbers::sqrt2;
    static constexpr double kRampSeconds = 0.020;
    // Added only when the estimated boost is positive. Stays inside the
    // 0.1 dB window around the magnitude peak; a full 0.1 does not survive
    // the float round trip. Keep this a double so it is not a float literal.
    static constexpr double kHeadroomMarginDb = 0.05;
    static constexpr float kLimiterCeiling = 0.999f;
    static constexpr double kLimiterReleaseSeconds = 0.15;
    // Keeps the gain at the crest through a low-frequency cycle so the
    // release does not pump a 60 Hz envelope into the treble.
    static constexpr double kLimiterHoldSeconds = 0.020;
    // Linked true-peak limiter. Lookahead stays under 5 ms.
    static constexpr double kTruePeakCeilingDb = -0.1;
    static constexpr double kLimiterLookaheadSeconds = 0.004;
    static constexpr double kLimiterAttackSeconds = 0.003;
    static constexpr int kHeadroomFrequencySamples = 1024;

    static constexpr std::array<double, kEqBandCount> kGraphicCentersHz{
        31.25, 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0,
    };

    /** Flat graphic EQ, headroom off. Same bits as value-initializing the graph target. */
    static EqParams defaults() noexcept { return {}; }
};

using DspSettings = EqParams;

}  // namespace howl
