#include "howl/dsp/graphic_eq.h"

#include "howl/dsp/eq/direct_form.h"
#include "howl/dsp/eq/smoothing.h"

#include <algorithm>
#include <cmath>

namespace howl {

void GraphicEq::setBandGainsDb(const std::array<float, kEqBandCount>& gainsDb) noexcept {
    for (std::size_t i = 0; i < bands_.size(); ++i) {
        bands_[i].targetDb = gainsDb[i];
    }
}

void GraphicEq::prepare(double sampleRate, int32_t channelCount) {
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || channelCount <= 0) {
        sampleRate_ = 0.0;
        return;
    }
    sampleRate_ = sampleRate;
    rampFrames_ = eqRampFrames(sampleRate);
    for (auto& band : bands_) {
        band.channels.resize(static_cast<std::size_t>(channelCount));
    }
    reset();
}

void GraphicEq::reset() noexcept {
    for (std::size_t i = 0; i < bands_.size(); ++i) {
        auto& band = bands_[i];
        band.appliedDb = band.targetDb;
        const double frequency = kBandCentersHz[i];
        if (frequency < sampleRate_ * 0.5) {
            band.current = band.destination = makePeak(sampleRate_, frequency, band.targetDb);
        }
        band.framesRemaining = 0;
        std::fill(band.channels.begin(), band.channels.end(), FilterState{});
    }
}

void GraphicEq::process(float* interleaved, int32_t frames) noexcept {
    if (interleaved == nullptr || frames <= 0) {
        return;
    }
    for (std::size_t i = 0; i < bands_.size(); ++i) {
        const double frequency = kBandCentersHz[i];
        if (frequency >= sampleRate_ * 0.5) {
            break;
        }

        auto& band = bands_[i];
        if (band.targetDb != band.appliedDb) {
            band.appliedDb = band.targetDb;
            // QA-FINDING: coefficient rebuild runs on the audio thread, on the
            // block where the target changes. It does not run on every block,
            // and it does not clear filter state. The ramp below is what avoids
            // a hard swap. Parametric coefficients are built on the control thread.
            band.destination = makePeak(sampleRate_, frequency, band.targetDb);
            band.framesRemaining = rampFrames_;
            // The stability inequalities for a normalized second-order denominator are linear.
            // Interpolating between these stable endpoints keeps each intermediate pole set stable.
            for (std::size_t j = 0; j < band.step.size(); ++j) {
                band.step[j] = (band.destination[j] - band.current[j]) / rampFrames_;
            }
        }

        float* sample = interleaved;
        auto processFrame = [&](const Coefficients& coefficients) {
            const auto [mix, a1, a2] = coefficients;
            // QA-FINDING: channel count is band.channels.size(), set in prepare().
            // process() does not receive a channel count. A stereo buffer passed
            // to a graph prepared for one channel walks L and R through one state.
            for (auto& state : band.channels) {
                const double input = *sample;
                // QA-OPT: each band quantizes back to float32 before the next band.
                // The recursion itself is double. A full-scale sink still clips
                // whatever this float is, if it lands outside [-1, 1].
                *sample++ = static_cast<float>(processGraphicPeakSample(state, input, mix, a1, a2));
            }
        };

        const int32_t ramping = std::min(frames, band.framesRemaining);
        for (int32_t frame = 0; frame < ramping; ++frame) {
            for (std::size_t j = 0; j < band.step.size(); ++j) {
                band.current[j] += band.step[j];
            }
            if (--band.framesRemaining == 0) {
                band.current = band.destination;
            }
            processFrame(band.current);
        }

        if (band.framesRemaining == 0 && band.current[0] == 0.0) {
            // QA-FINDING: state is cleared only after the ramp has reached mix == 0.
            // Output is already dry, so this reset is not a click. It does not run every block.
            if (ramping > 0) {
                std::fill(band.channels.begin(), band.channels.end(), FilterState{});
            }
            continue;
        }

        for (int32_t frame = ramping; frame < frames; ++frame) {
            processFrame(band.current);
        }

        // QA-OPT: this flush is once per block and only below 1e-30.
        // There is no ScopedNoDenormals / FTZ on the callback. The silence
        // benchmark did not show a denormal penalty while bands were boosted.
        for (auto& state : band.channels) {
            if (std::abs(state.y1) < 1.0e-30) state.y1 = 0.0;
            if (std::abs(state.y2) < 1.0e-30) state.y2 = 0.0;
        }
    }
}

}  // namespace howl
