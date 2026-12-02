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
        band.fromChannels.resize(static_cast<std::size_t>(channelCount));
    }
    reset();
}

void GraphicEq::reset() noexcept {
    for (std::size_t i = 0; i < bands_.size(); ++i) {
        auto& band = bands_[i];
        band.appliedDb = band.targetDb;
        const double frequency = kBandCentersHz[i];
        if (frequency < sampleRate_ * 0.5) {
            band.current = band.destination = band.from = makePeak(sampleRate_, frequency, band.targetDb);
        } else {
            band.current = band.destination = band.from = {};
        }
        band.framesRemaining = 0;
        std::fill(band.channels.begin(), band.channels.end(), FilterState{});
        std::fill(band.fromChannels.begin(), band.fromChannels.end(), FilterState{});
    }
}

void GraphicEq::process(double* interleaved, int32_t frames, int32_t channelCount) noexcept {
    if (interleaved == nullptr || frames <= 0 || channelCount <= 0) {
        return;
    }
    // Prepared channel count is the state vector length. A stereo buffer
    // passed to a mono prepare used to walk L and R through one state.
    if (bands_[0].channels.size() != static_cast<std::size_t>(channelCount) ||
        bands_[0].fromChannels.size() != static_cast<std::size_t>(channelCount)) {
        return;
    }

    for (std::size_t i = 0; i < bands_.size(); ++i) {
        const double frequency = kBandCentersHz[i];
        if (frequency >= sampleRate_ * 0.5) {
            break;
        }

        auto& band = bands_[i];
        if (band.targetDb != band.appliedDb) {
            // One redesign on the block where the target changes. The ramp
            // crossfades the two finished filters instead of blending coefficients.
            if (band.framesRemaining == 0) band.destination = band.current;
            band.from = band.destination;
            std::copy(band.channels.begin(), band.channels.end(), band.fromChannels.begin());
            band.appliedDb = band.targetDb;
            band.destination = makePeak(sampleRate_, frequency, band.targetDb);
            std::copy(band.fromChannels.begin(), band.fromChannels.end(), band.channels.begin());
            band.framesRemaining = rampFrames_;
        }

        double* sample = interleaved;
        const int32_t ramping = std::min(frames, band.framesRemaining);
        for (int32_t frame = 0; frame < ramping; ++frame) {
            const double t = 1.0 - static_cast<double>(--band.framesRemaining) /
                                        static_cast<double>(rampFrames_);
            const auto [fromMix, fromA1, fromA2] = band.from;
            const auto [toMix, toA1, toA2] = band.destination;
            for (int32_t channel = 0; channel < channelCount; ++channel) {
                const double input = *sample;
                const double outgoing = processGraphicPeakSample(
                    band.fromChannels[static_cast<std::size_t>(channel)], input, fromMix, fromA1, fromA2);
                const double incoming = processGraphicPeakSample(
                    band.channels[static_cast<std::size_t>(channel)], input, toMix, toA1, toA2);
                *sample++ = (1.0 - t) * outgoing + t * incoming;
            }
            if (band.framesRemaining == 0) {
                band.current = band.destination;
            }
        }

        if (band.framesRemaining == 0 && band.current[0] == 0.0) {
            // Dry output is already in the buffer. Drop the history once.
            if (ramping > 0) {
                std::fill(band.channels.begin(), band.channels.end(), FilterState{});
                std::fill(band.fromChannels.begin(), band.fromChannels.end(), FilterState{});
            }
            continue;
        }

        const auto [mix, a1, a2] = band.current;
        for (int32_t frame = ramping; frame < frames; ++frame) {
            for (int32_t channel = 0; channel < channelCount; ++channel) {
                const double input = *sample;
                *sample++ = processGraphicPeakSample(
                    band.channels[static_cast<std::size_t>(channel)], input, mix, a1, a2);
            }
        }

        for (auto& state : band.channels) {
            if (std::abs(state.y1) < 1.0e-30) state.y1 = 0.0;
            if (std::abs(state.y2) < 1.0e-30) state.y2 = 0.0;
        }
        for (auto& state : band.fromChannels) {
            if (std::abs(state.y1) < 1.0e-30) state.y1 = 0.0;
            if (std::abs(state.y2) < 1.0e-30) state.y2 = 0.0;
        }
    }
}

}  // namespace howl
