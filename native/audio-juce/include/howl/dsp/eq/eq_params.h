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
    // QA-FINDING: default false, and the Android/JNI API never sets it true.
    // Positive band or preamp gain therefore leaves the float stream above
    // 0 dBFS. A full-scale sink hard-clips that, which is the distortion.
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
    // Added only when the estimated boost is positive. Keep this a double:
    // the estimator adds it to a double, and 0.1f would not be the same bits.
    static constexpr double kHeadroomMarginDb = 0.1;
    static constexpr float kLimiterCeiling = 0.999f;
    static constexpr double kLimiterReleaseSeconds = 0.050;
    static constexpr int kHeadroomFrequencySamples = 1024;

    static constexpr std::array<double, kEqBandCount> kGraphicCentersHz{
        31.25, 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0,
    };

    /** Flat graphic EQ, headroom off. Same bits as value-initializing the graph target. */
    static EqParams defaults() noexcept { return {}; }
};

using DspSettings = EqParams;

}  // namespace howl
