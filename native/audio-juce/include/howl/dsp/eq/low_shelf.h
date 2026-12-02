#pragma once

#include "howl/dsp/parametric_filter.h"

namespace howl {

/**
 * RBJ low shelf, Q form (not the shelf-slope form).
 *   A     = 10^(gainDb / 40)
 *   alpha = sin(omega) / (2 Q)
 * Positive gain lifts frequencies below `frequencyHz`. See README_EQ.md.
 * The returned biquad is already divided by a0.
 */
BiquadCoefficients makeLowShelfCoefficients(
    double sampleRate, double frequencyHz, double gainDb, double q) noexcept;

}  // namespace howl
