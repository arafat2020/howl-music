#include "howl/dsp/parametric_filter.h"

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
    return std::isfinite(band.frequencyHz) && band.frequencyHz >= 20.0 &&
        band.frequencyHz <= 22000.0 && std::isfinite(band.gainDb) &&
        band.gainDb >= -12.0 && band.gainDb <= 12.0 &&
        std::isfinite(band.q) && band.q >= 0.3 && band.q <= 10.0;
}

BiquadCoefficients makeParametricFilter(double sampleRate, const ParametricBand& band) noexcept {
    if (!std::isfinite(sampleRate) || !isValidParametricBand(band) ||
        band.frequencyHz >= sampleRate * 0.5 || band.gainDb == 0.0) {
        return {};
    }
    const double omega = 2.0 * std::numbers::pi * band.frequencyHz / sampleRate;
    const double cosine = std::cos(omega);
    const double amplitude = std::pow(10.0, band.gainDb / 40.0);
    const double alpha = std::sin(omega) / (2.0 * band.q);
    double a0;
    BiquadCoefficients c;
    switch (band.type) {
        case ParametricFilterType::Peak:
            a0 = 1.0 + alpha / amplitude;
            c = {1.0 + alpha * amplitude, -2.0 * cosine, 1.0 - alpha * amplitude,
                 -2.0 * cosine, 1.0 - alpha / amplitude};
            break;
        case ParametricFilterType::LowShelf:
        case ParametricFilterType::HighShelf: {
            const double direction = band.type == ParametricFilterType::LowShelf ? 1.0 : -1.0;
            const double sum = amplitude + 1.0;
            const double difference = amplitude - 1.0;
            const double slope = 2.0 * std::sqrt(amplitude) * alpha;
            const double numeratorBase = sum - direction * difference * cosine;
            const double denominatorBase = sum + direction * difference * cosine;
            a0 = denominatorBase + slope;
            c = {amplitude * (numeratorBase + slope),
                 direction * 2.0 * amplitude * (difference - direction * sum * cosine),
                 amplitude * (numeratorBase - slope),
                 -direction * 2.0 * (difference + direction * sum * cosine),
                 denominatorBase - slope};
            break;
        }
        default:
            return {};
    }
    c = {c.b0 / a0, c.b1 / a0, c.b2 / a0, c.a1 / a0, c.a2 / a0};
    // Frequencies extremely close to Nyquist can round onto the stability boundary.
    if (std::abs(c.a2) >= 1.0 || 1.0 + c.a1 + c.a2 <= 0.0 ||
        1.0 - c.a1 + c.a2 <= 0.0) {
        return {};
    }
    return c;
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
