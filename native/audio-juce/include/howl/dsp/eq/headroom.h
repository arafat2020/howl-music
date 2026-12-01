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
 *   1. A static trim, applied by lowering the preamp target. It is
 *      max(0, the positive peak of the EQ magnitude response) plus a 0.1 dB
 *      margin. The preamp is not folded into that peak, so raising the
 *      preamp still raises the output. Cuts, whose response never exceeds
 *      0 dB, do not add trim.
 *   2. A sample peak guard after the EQ. It is the backstop for signals the
 *      magnitude peak does not bound. It leaves samples that are already
 *      inside full scale alone, and one gain is shared by every channel.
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
