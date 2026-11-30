#pragma once

#include <array>
#include <cstdint>

namespace howl {

enum class ParametricFilterType : uint8_t { Peak, LowShelf, HighShelf };

struct ParametricBand {
    ParametricFilterType type = ParametricFilterType::Peak;
    double frequencyHz = 1000.0;
    double gainDb = 0.0;
    double q = 0.7071067811865476;
    bool operator==(const ParametricBand&) const = default;
};

/** Normalized numerator b0/b1/b2 and denominator 1/a1/a2. */
struct BiquadCoefficients {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;

    double magnitude(double sampleRate, double frequencyHz) const noexcept;
    std::array<double, 5> values() const noexcept { return {b0, b1, b2, a1, a2}; }
    bool operator==(const BiquadCoefficients&) const = default;
};

bool isValidParametricBand(const ParametricBand& band) noexcept;

/** Invalid bands and bands at or above Nyquist produce exact identity. */
BiquadCoefficients makeParametricFilter(double sampleRate, const ParametricBand& band) noexcept;

}  // namespace howl
