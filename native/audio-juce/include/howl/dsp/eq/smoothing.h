#pragma once

#include <cstdint>

namespace howl {

/**
 * Shared length of the 20 ms linear ramps.
 * Preamp ramps in linear amplitude. Graphic residual coefficients and
 * parametric biquad coefficients ramp in coefficient space.
 * The per-sample step stays next to each ramp so the arithmetic is unchanged.
 */
int32_t eqRampFrames(double sampleRate) noexcept;

}  // namespace howl
