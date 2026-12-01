#include "howl/dsp/eq/smoothing.h"

#include "howl/dsp/eq/eq_params.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace howl {

int32_t eqRampFrames(double sampleRate) noexcept {
    return static_cast<int32_t>(std::clamp(
        std::ceil(sampleRate * EqParams::kRampSeconds), 1.0,
        static_cast<double>(std::numeric_limits<int32_t>::max())));
}

}  // namespace howl
