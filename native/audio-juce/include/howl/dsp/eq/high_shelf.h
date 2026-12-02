#pragma once

#include "howl/dsp/parametric_filter.h"

namespace howl {

/**
 * RBJ high shelf, Q form. Same design as the low shelf with the cosine
 * terms flipped (direction = -1 in the original combined implementation).
 * The returned biquad is already divided by a0.
 */
BiquadCoefficients makeHighShelfCoefficients(
    double sampleRate, double frequencyHz, double gainDb, double q) noexcept;

}  // namespace howl
