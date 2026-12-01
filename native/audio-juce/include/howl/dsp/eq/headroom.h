#pragma once

#include "howl/dsp/eq_state.h"

#include <array>
#include <cstdint>

namespace howl {

/**
 * GAIN STAGING / HEADROOM.
 *
 * Off unless EqParams::autoHeadroom is true. Engine playback opts in.
 * A ProcessGraph caller that leaves the flag false still runs untrimmed.
 *
 * Two mechanisms:
 *   1. A static trim, applied by lowering the preamp target. The trim is
 *      preamp plus the larger of the sampled magnitude peak and the
 *      impulse-response l1 peak, plus a 0.1 dB margin. The l1 norm bounds
 *      every input whose sample peak is 1, which a magnitude grid does not.
 *   2. A sample peak guard after the EQ. It is a last-resort ceiling at
 *      0.999 with instant attack and a 50 ms release, one gain for every
 *      channel. Ordinary boosts should already be inside the trim.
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
    float peakRelease,
    float& minimumGain,
    std::uint64_t& samplesSeen,
    std::uint64_t& samplesUnder1Db) noexcept;

}  // namespace howl
