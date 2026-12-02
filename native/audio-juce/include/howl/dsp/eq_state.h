#pragma once

#include "howl/dsp/parametric_filter.h"

#include <array>
#include <cstddef>

namespace howl {

inline constexpr std::size_t kEqBandCount = 10;

enum class EqMode { Graphic, Parametric };

struct EqState {
    float preampDb;
    std::array<float, kEqBandCount> bandsDb;
};

struct DspSettings : EqState {
    EqMode mode = EqMode::Graphic;
    bool autoHeadroom = false;
    std::array<ParametricBand, kEqBandCount> parametricBands{};
    unsigned parametricBandCount = 0;
};

}  // namespace howl
