#pragma once

#include <cstdint>

namespace howl {

/**
 * Shared length of the 20 ms ramps.
 * Preamp ramps in linear amplitude. Graphic and parametric bands crossfade
 * the finished endpoint filters so a coefficient blend cannot overshoot.
 */
int32_t eqRampFrames(double sampleRate) noexcept;

}  // namespace howl
