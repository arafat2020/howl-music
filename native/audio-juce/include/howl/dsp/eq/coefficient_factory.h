#pragma once

#include "howl/dsp/eq/high_shelf.h"
#include "howl/dsp/eq/low_shelf.h"
#include "howl/dsp/eq/peak_band.h"

namespace howl {

/**
 * Map of who builds coefficients.
 *
 * Playback entry points, kept on their original names:
 *   makeParametricFilter          parametric bands, plus the stability gate
 *   GraphicEq::makePeak           private; graphic residual {mix, a1, a2}
 *   GraphicEq::responseCoefficients   normalized biquad for the UI and headroom
 *
 * The three band files own the cookbook math. This factory only decides which
 * band to call and which requests become an exact identity filter.
 */

}  // namespace howl
