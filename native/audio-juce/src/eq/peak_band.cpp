#include "howl/dsp/eq/peak_band.h"

#include "howl/dsp/eq/eq_params.h"

#include <cmath>
#include <numbers>

#if HOWL_WITH_JUCE
#include <juce_dsp/juce_dsp.h>
#endif

namespace howl {

BiquadCoefficients makePeakCoefficients(
    double sampleRate, double frequencyHz, double gainDb, double q) noexcept {
    const double omega = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    const double cosine = std::cos(omega);
    const double amplitude = std::pow(10.0, gainDb / 40.0);
    const double alpha = std::sin(omega) / (2.0 * q);
    const double a0 = 1.0 + alpha / amplitude;
    const BiquadCoefficients c{
        1.0 + alpha * amplitude, -2.0 * cosine, 1.0 - alpha * amplitude,
        -2.0 * cosine, 1.0 - alpha / amplitude};
    return {c.b0 / a0, c.b1 / a0, c.b2 / a0, c.a1 / a0, c.a2 / a0};
}

std::array<double, 3> makeGraphicPeakResidual(
    double sampleRate, double frequencyHz, float gainDb) noexcept {
#if HOWL_WITH_JUCE
    // JUCE's gainFactor is linear, not dB. 10^(dB/20) is correct.
    // makePeakFilter then takes sqrt, which is the RBJ A = 10^(dB/40).
    const double gain = std::pow(10.0, gainDb / 20.0);
    const auto c = juce::dsp::IIR::ArrayCoefficients<double>::makePeakFilter(
        sampleRate, frequencyHz, EqParams::kGraphicQ, gain);
#else
    const double a = std::pow(10.0, gainDb / 40.0);
    const double omega = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    const double alpha = std::sin(omega) / (2.0 * EqParams::kGraphicQ);
    const double c1 = -2.0 * std::cos(omega);
    const std::array<double, 6> c{1.0 + alpha * a, c1, 1.0 - alpha * a,
                                  1.0 + alpha / a, c1, 1.0 - alpha / a};
#endif
    // {mix, a1, a2}. mix is (b0 - a0) / a0. At 0 dB, b0 == a0 and mix is 0.
    return {(c[0] - c[3]) / c[3], c[4] / c[3], c[5] / c[3]};
}

}  // namespace howl
