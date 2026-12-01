#pragma once

#include "howl/dsp/parametric_filter.h"

#include <array>

namespace howl {

/**
 * RBJ peaking EQ, Q form, normalized by a0.
 *   A     = 10^(gainDb / 40)
 *   alpha = sin(omega) / (2 Q)
 * Center gain is exactly `gainDb` for a stable band inside Nyquist.
 */
BiquadCoefficients makePeakCoefficients(
    double sampleRate, double frequencyHz, double gainDb, double q) noexcept;

/**
 * Graphic-band residual coefficients {mix, a1, a2}.
 * Q is the fixed graphic Q (sqrt(2)), not the parametric Q knob.
 * mix == 0 at 0 dB. Host builds may ask JUCE for the same RBJ peak first.
 */
std::array<double, 3> makeGraphicPeakResidual(
    double sampleRate, double frequencyHz, float gainDb) noexcept;

}  // namespace howl
