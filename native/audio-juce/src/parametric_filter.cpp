#include "howl/dsp/parametric_filter.h"

#include "howl/dsp/eq/eq_params.h"

#include <cmath>
#include <complex>
#include <limits>
#include <numbers>

namespace howl {

bool isValidParametricBand(const ParametricBand& band) noexcept {
    switch (band.type) {
        case ParametricFilterType::Peak:
        case ParametricFilterType::LowShelf:
        case ParametricFilterType::HighShelf:
            break;
        default:
            return false;
    }
    // QA-FINDING: Q below 0.3 (including 0) and frequencies outside 20 Hz..22 kHz
    // are rejected. They do not reach the biquad, so they are not the instability
    // that distorts playback. makeParametricFilter turns a rejected band into identity.
    return std::isfinite(band.frequencyHz) && band.frequencyHz >= EqParams::kFrequencyMinHz &&
        band.frequencyHz <= EqParams::kFrequencyMaxHz && std::isfinite(band.gainDb) &&
        band.gainDb >= EqParams::kBandMinDb && band.gainDb <= EqParams::kBandMaxDb &&
        std::isfinite(band.q) && band.q >= EqParams::kQMin && band.q <= EqParams::kQMax;
}

double BiquadCoefficients::magnitude(double sampleRate, double frequencyHz) const noexcept {
    if (!std::isfinite(sampleRate) || sampleRate <= 0 || !std::isfinite(frequencyHz) ||
        frequencyHz < 0 || frequencyHz > sampleRate * 0.5) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto z = std::polar(1.0, -2.0 * std::numbers::pi * frequencyHz / sampleRate);
    return std::abs((b0 + z * (b1 + z * b2)) / (1.0 + z * (a1 + z * a2)));
}

}  // namespace howl
