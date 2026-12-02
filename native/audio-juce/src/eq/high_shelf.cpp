#include "howl/dsp/eq/high_shelf.h"

#include <cmath>
#include <numbers>

namespace howl {

BiquadCoefficients makeHighShelfCoefficients(
    double sampleRate, double frequencyHz, double gainDb, double q) noexcept {
    const double omega = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    const double cosine = std::cos(omega);
    const double amplitude = std::pow(10.0, gainDb / 40.0);
    const double alpha = std::sin(omega) / (2.0 * q);
    // direction -1 flips the shelf up. Do not "simplify" this back into the low shelf
    // unless both bands are supposed to change together.
    constexpr double direction = -1.0;
    const double sum = amplitude + 1.0;
    const double difference = amplitude - 1.0;
    const double slope = 2.0 * std::sqrt(amplitude) * alpha;
    const double numeratorBase = sum - direction * difference * cosine;
    const double denominatorBase = sum + direction * difference * cosine;
    const double a0 = denominatorBase + slope;
    const BiquadCoefficients c{
        amplitude * (numeratorBase + slope),
        direction * 2.0 * amplitude * (difference - direction * sum * cosine),
        amplitude * (numeratorBase - slope),
        -direction * 2.0 * (difference + direction * sum * cosine),
        denominatorBase - slope};
    return {c.b0 / a0, c.b1 / a0, c.b2 / a0, c.a1 / a0, c.a2 / a0};
}

}  // namespace howl
