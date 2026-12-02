#pragma once

#include "howl/dsp/parametric_filter.h"

namespace howl {

/**
 * One direct-form I sample. Parametric low shelf, peak, and high shelf all
 * use this runner. The band type is already baked into the coefficients.
 *
 * State fields are x1, x2, y1, y2, in that order. The update
 * {x, previous x1, y, previous y1} shifts the history by one sample.
 */
template <typename State>
inline double processDirectForm1(State& state, double x, const BiquadCoefficients& c) noexcept {
    const double y = c.b0 * x + c.b1 * state.x1 + c.b2 * state.x2 - c.a1 * state.y1 - c.a2 * state.y2;
    state = {x, state.x1, y, state.y1};
    return y;
}

/**
 * Graphic peaking sample.
 * A normalized RBJ peak is dry input plus a band-pass residual. `mix` is the
 * only coefficient that is zero at 0 dB, so a flat band can skip the work and
 * still be bit-exact unity. `a1` and `a2` are the normalized denominator.
 */
template <typename State>
inline double processGraphicPeakSample(State& state, double input, double mix, double a1, double a2) noexcept {
    const double residual = input - state.x2 - a1 * state.y1 - a2 * state.y2;
    state.x2 = state.x1;
    state.x1 = input;
    state.y2 = state.y1;
    state.y1 = residual;
    return input + mix * residual;
}

}  // namespace howl
