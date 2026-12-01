#include "gain_node.h"

#include "howl/dsp/eq/smoothing.h"

#include <algorithm>
#include <cmath>

namespace howl {

void GainNode::setTargetGainDb(float gainDb, bool applyImmediately) noexcept {
    if (!std::isfinite(gainDb)) return;
    if (targetDb_ == gainDb && !applyImmediately) return;
    targetDb_ = gainDb;
    // Linear amplitude, not a raw dB multiply. 10^(dB/20).
    target_ = std::pow(10.0f, gainDb / 20.0f);
    if (applyImmediately) {
        current_ = destination_ = target_;
        framesRemaining_ = 0;
        step_ = 0.0f;
    }
}

void GainNode::prepare(double sampleRate) noexcept {
    rampFrames_ = eqRampFrames(sampleRate);
    reset();
}

void GainNode::reset() noexcept {
    current_ = destination_ = target_;
    framesRemaining_ = 0;
}

void GainNode::process(double* samples, int32_t frames, int32_t channels) noexcept {
    if (samples == nullptr || frames <= 0 || channels <= 0) return;
    const float target = target_;
    if (target != destination_) {
        destination_ = target;
        framesRemaining_ = rampFrames_;
        step_ = (destination_ - current_) / static_cast<float>(rampFrames_);
    }

    const int32_t ramping = std::min(frames, framesRemaining_);
    for (int32_t frame = 0; frame < ramping; ++frame) {
        current_ += step_;
        if (--framesRemaining_ == 0) {
            current_ = destination_;
        }
        for (int32_t channel = 0; channel < channels; ++channel) {
            *samples++ *= current_;
        }
    }

    if (current_ != 1.0f) {
        for (int32_t frame = ramping; frame < frames; ++frame) {
            for (int32_t channel = 0; channel < channels; ++channel) {
                *samples++ *= current_;
            }
        }
    }
}

}  // namespace howl
