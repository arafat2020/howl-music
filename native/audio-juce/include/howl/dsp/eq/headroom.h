#pragma once

#include "howl/dsp/eq_state.h"

#include <array>
#include <cstdint>

namespace howl {

/**
 * GAIN STAGING / HEADROOM.
 *
 * This is the only stage that tries to keep boosted EQ inside full scale.
 * It is off unless EqParams::autoHeadroom is true. The shipping control API
 * does not turn it on. See the QA-FINDING on EqParams::autoHeadroom.
 *
 * Two different mechanisms live here, and they are not the same knob:
 *   1. A static trim, applied by lowering the preamp target. It is
 *      preamp + estimated magnitude peak + a 0.1 dB margin, or 0 if that
 *      boost is not positive.
 *   2. A sample peak guard after the EQ. Instant attack at 0.999, 50 ms
 *      release, one gain for every channel. This is a limiter. It distorts
 *      when the static trim is not enough.
 */

float estimateHeadroomAttenuationDb(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& parametric);

void applySamplePeakGuard(
    float* samples,
    int32_t frames,
    int32_t channelCount,
    bool enabled,
    float& peakGain,
    float peakRelease) noexcept;

}  // namespace howl
