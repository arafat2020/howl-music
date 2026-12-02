#include "howl/dsp/eq/headroom.h"

#include "howl/dsp/graphic_eq.h"

#include <algorithm>
#include <cmath>

namespace howl {

float estimateHeadroomAttenuationDb(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& parametric) {
    auto filters = parametric;
    if (state.mode == EqMode::Graphic) {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            filters[i] = GraphicEq::responseCoefficients(sampleRate, i, state.bandsDb[i]);
        }
    }
    auto magnitude = [&](double frequency) {
        double combined = 1.0;
        for (const auto& filter : filters) {
            if (filter != BiquadCoefficients{}) combined *= filter.magnitude(sampleRate, frequency);
        }
        return combined;
    };
    const auto nyquist = sampleRate * 0.5;
    double peak = std::max(magnitude(0.0), magnitude(nyquist));
    const auto low = std::min(1.0, nyquist);
    // QA-FINDING: this is a sampled steady-state magnitude, not a peak bound.
    // Mixed signals and the in-between frequencies can still exceed it. The
    // sample guard below then limits, which is itself distortion.
    for (int i = 1; i < EqParams::kHeadroomFrequencySamples; ++i) {
        peak = std::max(peak, magnitude(low * std::pow(nyquist / low, i / 1024.0)));
    }
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const auto center = state.mode == EqMode::Graphic
            ? GraphicEq::kBandCentersHz[i] : state.parametricBands[i].frequencyHz;
        if (center < nyquist) peak = std::max(peak, magnitude(center));
    }
    const double boost = state.preampDb + 20.0 * std::log10(peak);
    return boost > 0.0 ? static_cast<float>(boost + EqParams::kHeadroomMarginDb) : 0.0f;
}

void applySamplePeakGuard(
    float* samples,
    int32_t frames,
    int32_t channelCount,
    bool enabled,
    float& peakGain,
    float peakRelease) noexcept {
    // QA-FINDING: instant attack to 0.999 and a 50 ms release. When this
    // engages it changes the waveform (harmonics and pumping). It only runs
    // when auto-headroom is on, which the app does not enable.
    if (!enabled) return;
    constexpr float ceiling = EqParams::kLimiterCeiling;
    for (int32_t frame = 0; frame < frames; ++frame, samples += channelCount) {
        float peak = 0.0f;
        for (int32_t channel = 0; channel < channelCount; ++channel) {
            peak = std::max(peak, std::abs(samples[channel]));
        }
        const float limit = peak > ceiling ? ceiling / peak : 1.0f;
        peakGain = std::min(limit, peakGain + (1.0f - peakGain) * peakRelease);
        if (peakGain < 1.0f) {
            for (int32_t channel = 0; channel < channelCount; ++channel) {
                samples[channel] *= peakGain;
            }
        }
    }
}

}  // namespace howl
