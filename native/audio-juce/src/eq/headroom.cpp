#include "howl/dsp/eq/headroom.h"

#include "howl/dsp/graphic_eq.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace howl {
namespace {

double cascadeMagnitude(
    const std::array<BiquadCoefficients, kEqBandCount>& filters,
    double sampleRate,
    double frequency) {
    double combined = 1.0;
    for (const auto& filter : filters) {
        if (filter != BiquadCoefficients{}) combined *= filter.magnitude(sampleRate, frequency);
    }
    return combined;
}

// Golden-section search of one bracket. The response of a short cascade is
// smooth between the coarse samples, so this lands on the true local peak.
double refinePeak(
    const std::array<BiquadCoefficients, kEqBandCount>& filters,
    double sampleRate,
    double left,
    double right) {
    constexpr double kInvPhi = 0.6180339887498948;
    double a = left;
    double b = right;
    double c = b - (b - a) * kInvPhi;
    double d = a + (b - a) * kInvPhi;
    double mc = cascadeMagnitude(filters, sampleRate, c);
    double md = cascadeMagnitude(filters, sampleRate, d);
    for (int i = 0; i < 40; ++i) {
        if (mc > md) {
            b = d;
            d = c;
            md = mc;
            c = b - (b - a) * kInvPhi;
            mc = cascadeMagnitude(filters, sampleRate, c);
        } else {
            a = c;
            c = d;
            mc = md;
            d = a + (b - a) * kInvPhi;
            md = cascadeMagnitude(filters, sampleRate, d);
        }
    }
    return std::max(mc, md);
}

double magnitudePeakGain(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& filters) {
    const double nyquist = sampleRate * 0.5;
    if (!(nyquist > 0.0) || !std::isfinite(nyquist)) return 1.0;
    constexpr int kGrid = 2048;
    const double dc = cascadeMagnitude(filters, sampleRate, 0.0);
    const double top = cascadeMagnitude(filters, sampleRate, nyquist);
    double best = std::max(dc, top);
    double bestHz = top >= dc ? nyquist : 0.0;
    double previous = dc;
    for (int i = 1; i <= kGrid; ++i) {
        const double hz = nyquist * static_cast<double>(i) / kGrid;
        const double level = cascadeMagnitude(filters, sampleRate, hz);
        if (level >= previous && level >= best) {
            best = level;
            bestHz = hz;
        }
        previous = level;
    }
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const double center = state.mode == EqMode::Graphic
            ? GraphicEq::kBandCentersHz[i] : state.parametricBands[i].frequencyHz;
        if (!(center > 0.0) || center >= nyquist) continue;
        const double level = cascadeMagnitude(filters, sampleRate, center);
        if (level > best) {
            best = level;
            bestHz = center;
        }
    }
    const double bracket = std::max(nyquist / kGrid, 1.0);
    const double left = std::max(0.0, bestHz - bracket);
    const double right = std::min(nyquist, bestHz + bracket);
    if (right > left) best = std::max(best, refinePeak(filters, sampleRate, left, right));
    return std::max(best, 1.0e-12);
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
    // The preamp stays outside this peak. Folding it in would cancel every
    // preamp move, and the impulse-response sum over-reads cuts and bass.
    const double peakDb = 20.0 * std::log10(magnitudePeakGain(sampleRate, state, filters));
    if (!std::isfinite(peakDb) || peakDb <= 0.0) return 0.0f;
    return static_cast<float>(peakDb + EqParams::kHeadroomMarginDb);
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
    // Full scale, not 0.999. A flat 0 dBFS sine already touches 1 and must
    // pass through unchanged. Only a sample outside [-1, 1] is reduced,
    // and only down to full scale.
    constexpr float fullScale = 1.0f;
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
            const float limit = peak > fullScale ? fullScale / peak : 1.0f;
            const float released = peakGain + (1.0f - peakGain) * peakRelease;
            float next = std::min(limit, released);
            // Release reaches unity exactly once the remaining cut is gone in float.
            if (limit >= 1.0f && (next >= 1.0f || next == peakGain)) next = 1.0f;
            peakGain = next;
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
