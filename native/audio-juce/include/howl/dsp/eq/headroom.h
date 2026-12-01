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
 *   2. A linked true-peak limiter after the EQ. The audio is delayed by the
 *      lookahead, and one gain is applied as each sample leaves that delay.
 *      4x peak detection. At or below 0 dBFS true peak the gain is exactly
 *      1, so the output is the input shifted by the delay and nothing else.
 *      Above that the gain pulls the signal toward a -0.1 dBTP ceiling.
 *      Lookahead under 5 ms, finite attack, hold, release that reaches 1.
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

    /** Samples the audio path is currently delayed. 0 while the limiter is bypassed. */
    int32_t latencyFrames() const noexcept {
        return delaying_ && bypassFade_ == 0 && engageFade_ == 0 ? lookahead_ : 0;
    }
    float gain() const noexcept { return gain_; }
    float ceiling() const noexcept { return ceiling_; }
    bool prepared() const noexcept { return prepared_; }

    void process(float* interleaved, int32_t frames, int32_t channels, bool enabled) noexcept;
    /** 4x peak of one block. `frames` must be at most the prepared block size. */
    float scanTruePeak(const float* interleaved, int32_t frames) noexcept;

private:
    static constexpr int kTaps = 8;
    static constexpr int kPhases = 3;
    // A hard step reconstructed by a 64-tap 4x Kaiser reads about 1.12 times
    // the sample height. Aim the samples lower so that reconstruction stays
    // at or under the -0.1 dBTP ceiling.
    static constexpr float kReconstructionMargin = 1.15f;

    void designKernel() noexcept;
    void captureHistory(const float* interleaved, int32_t frames) noexcept;
    float sampleAt(const float* interleaved, int32_t frames, int32_t channel, int32_t index) const noexcept;
    float scan(const float* interleaved, int32_t frames) noexcept;

    double sampleRate_ = 0.0;
    int32_t lookahead_ = 0;
    int32_t channels_ = 0;
    int32_t maxBlock_ = 0;
    float ceiling_ = 0.9885531f;
    float sampleTarget_ = 0.9885531f;
    float attackStep_ = 1.0f;
    float releaseStep_ = 1.0f;
    float gain_ = 1.0f;
    int32_t holdSamples_ = 1;
    int32_t holdLeft_ = 0;
    int32_t attackSpan_ = 1;
    int32_t delayPos_ = 0;
    int32_t bypassFade_ = 0;
    int32_t engageFade_ = 0;
    int32_t resetFade_ = 0;
    bool delaying_ = false;
    bool passedAudio_ = false;
    bool prepared_ = false;
    float kernel_[kPhases][kTaps]{};
    std::vector<float> history_;
    std::vector<float> truePeak_;
    std::vector<float> allowed_;
    std::vector<float> delay_;
    std::vector<float> gainDelay_;
    std::vector<float> lastOut_;
    std::vector<float> scratch_;
    std::vector<float> envelope_;
    std::vector<float> delayNext_;
    std::vector<float> gainNext_;
};

}  // namespace howl
