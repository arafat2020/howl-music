#include "howl/dsp/eq/headroom.h"

#include "howl/dsp/eq/direct_form.h"
#include "howl/dsp/graphic_eq.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace howl {
namespace {

double sinePeakGain(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& filters) {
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
    for (int i = 1; i < EqParams::kHeadroomFrequencySamples; ++i) {
        peak = std::max(peak, magnitude(low * std::pow(nyquist / low, i / 1024.0)));
    }
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const auto center = state.mode == EqMode::Graphic
            ? GraphicEq::kBandCentersHz[i] : state.parametricBands[i].frequencyHz;
        if (center > 0.0 && center < nyquist) peak = std::max(peak, magnitude(center));
    }
    return peak;
}

// Sum of the absolute impulse response. For any input with |x| <= 1,
// the filter output stays within this gain. A magnitude grid does not.
double impulsePeakGain(const std::array<BiquadCoefficients, kEqBandCount>& filters, double sampleRate) {
    struct State {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
    std::array<BiquadCoefficients, kEqBandCount> active{};
    std::array<State, kEqBandCount> state{};
    int count = 0;
    for (const auto& filter : filters) {
        if (filter != BiquadCoefficients{}) active[count++] = filter;
    }
    if (count == 0 || !std::isfinite(sampleRate) || sampleRate <= 0.0) return 1.0;

    const int maxSamples = static_cast<int>(std::clamp(sampleRate * 2.0, 4096.0, 200000.0));
    double sum = 0.0;
    int quiet = 0;
    for (int n = 0; n < maxSamples; ++n) {
        double sample = n == 0 ? 1.0 : 0.0;
        for (int i = 0; i < count; ++i) {
            sample = processDirectForm1(state[static_cast<std::size_t>(i)], sample, active[static_cast<std::size_t>(i)]);
        }
        sum += std::abs(sample);
        if (std::abs(sample) < 1.0e-11) {
            if (++quiet >= 128) break;
        } else {
            quiet = 0;
        }
    }
    return std::max(sum, 1.0e-12);
}

}  // namespace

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
    const double peak = std::max(sinePeakGain(sampleRate, state, filters), impulsePeakGain(filters, sampleRate));
    const double boost = state.preampDb + 20.0 * std::log10(peak);
    if (!std::isfinite(boost) || boost <= 0.0) return 0.0f;
    return static_cast<float>(boost + EqParams::kHeadroomMarginDb);
}

void applySamplePeakGuard(
    float* samples,
    int32_t frames,
    int32_t channelCount,
    bool enabled,
    float& peakGain,
    float peakRelease,
    float& minimumGain,
    std::uint64_t& samplesSeen,
    std::uint64_t& samplesUnder1Db) noexcept {
    // Safety ceiling after the l1 trim. Attack is instant because this
    // stage has no lookahead: a sample that is already over the ceiling
    // has to be brought down on this sample. The trim is what keeps
    // ordinary boosts from landing here.
    if (!enabled || samples == nullptr || frames <= 0 || channelCount <= 0) return;
    constexpr float ceiling = EqParams::kLimiterCeiling;
    // 10^(-1/20). Reduction is under 1 dB while the applied gain is above this.
    constexpr float kGainAbove1DbReduction = 0.8912509381337456f;
    for (int32_t frame = 0; frame < frames; ++frame, samples += channelCount) {
        float peak = 0.0f;
        bool finite = true;
        for (int32_t channel = 0; channel < channelCount; ++channel) {
            const float sample = samples[channel];
            if (!std::isfinite(sample)) {
                finite = false;
                break;
            }
            peak = std::max(peak, std::abs(sample));
        }
        // A non-finite sample must not poison the shared gain.
        if (finite) {
            const float limit = peak > ceiling ? ceiling / peak : 1.0f;
            peakGain = std::min(limit, peakGain + (1.0f - peakGain) * peakRelease);
            if (peakGain < 1.0f) {
                for (int32_t channel = 0; channel < channelCount; ++channel) {
                    samples[channel] *= peakGain;
                }
            }
        }
        minimumGain = std::min(minimumGain, peakGain);
        ++samplesSeen;
        if (peakGain > kGainAbove1DbReduction) ++samplesUnder1Db;
    }
}

}  // namespace howl
