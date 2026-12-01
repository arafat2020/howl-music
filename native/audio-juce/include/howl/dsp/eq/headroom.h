#pragma once

#include "howl/dsp/eq_state.h"

#include <array>
#include <cstdint>
#include <vector>

namespace howl {

/**
 * GAIN STAGING / HEADROOM.
 *
 * Off unless EqParams::autoHeadroom is true. Engine playback opts in.
 * A ProcessGraph caller that leaves the flag false still runs untrimmed.
 *
 * Two mechanisms:
 *   1. A static trim, applied by lowering the preamp target. It is
 *      max(0, the positive peak of the EQ magnitude response) plus a small
 *      margin that stays inside 0.1 dB of that peak. The preamp is not
 *      folded into that peak, so raising the preamp still raises the output.
 *      Cuts, whose response never exceeds 0 dB, do not add trim.
 *   2. A linked true-peak limiter after the EQ. 4x oversampling. It is a
 *      no-op at or below 0 dBFS true peak (gain exactly 1, samples
 *      unchanged). Above that it pulls the signal to a -0.1 dBTP ceiling.
 *      Lookahead under 5 ms, finite attack, smooth release that reaches
 *      unity inside the release time. One gain for every channel.
 */

float estimateHeadroomAttenuationDb(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& parametric);

/** Linear -0.1 dBTP ceiling. */
float truePeakCeilingLinear() noexcept;

/**
 * 4x oversampled peak of an interleaved buffer. Same kernel as the limiter.
 * Not for the audio thread: it may allocate.
 */
float interleavedTruePeak4x(const float* interleaved, int32_t frames, int32_t channels);

class TruePeakLimiter {
public:
    void prepare(double sampleRate, int32_t maxBlock, int32_t channels);
    void reset() noexcept;

    int32_t latencyFrames() const noexcept { return lookahead_; }
    float gain() const noexcept { return gain_; }
    float ceiling() const noexcept { return ceiling_; }
    bool prepared() const noexcept { return prepared_; }

    void process(float* interleaved, int32_t frames, int32_t channels, bool enabled) noexcept;
    /** 4x peak of one block. `frames` must be at most the prepared block size. */
    float scanTruePeak(const float* interleaved, int32_t frames) noexcept;

private:
    static constexpr int kTaps = 8;
    static constexpr int kPhases = 3;

    void designKernel() noexcept;
    void captureHistory(const float* interleaved, int32_t frames) noexcept;
    float sampleAt(const float* interleaved, int32_t frames, int32_t channel, int32_t index) const noexcept;
    float scan(const float* interleaved, int32_t frames) noexcept;

    double sampleRate_ = 0.0;
    int32_t lookahead_ = 0;
    int32_t channels_ = 0;
    int32_t maxBlock_ = 0;
    float ceiling_ = 0.9885531f;
    float attackStep_ = 1.0f;
    float releaseStep_ = 1.0f;
    float gain_ = 1.0f;
    int32_t holdSamples_ = 1;
    int32_t holdLeft_ = 0;
    bool prepared_ = false;
    float kernel_[kPhases][kTaps]{};
    std::vector<float> history_;
    std::vector<float> truePeak_;
    std::vector<float> allowed_;
    std::vector<int> window_;
};

}  // namespace howl
