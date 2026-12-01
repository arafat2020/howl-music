#pragma once

#include "howl/dsp/eq_state.h"

#include <array>
#include <cstdint>
#include <vector>

namespace howl {

class GraphicEq {
public:
    static constexpr std::array<double, kEqBandCount> kBandCentersHz = EqParams::kGraphicCentersHz;

    static BiquadCoefficients responseCoefficients(double sampleRate, std::size_t band, float gainDb) noexcept;

    /** Called by the graph with validated targets at a block boundary. */
    void setBandGainsDb(const std::array<float, kEqBandCount>& gainsDb) noexcept;
    void prepare(double sampleRate, int32_t channelCount);
    void reset() noexcept;

    /**
     * In-place graphic peaks. `channelCount` must match prepare().
     * A mismatch leaves the buffer unchanged.
     * Samples stay double so the next band does not quantize to float32.
     */
    void process(double* interleaved, int32_t frames, int32_t channelCount) noexcept;

private:
    struct FilterState {
        double x1 = 0.0;
        double x2 = 0.0;
        double y1 = 0.0;
        double y2 = 0.0;
    };

    // Residual mix, a1, a2. Only the mix goes to zero at flat.
    using Coefficients = std::array<double, 3>;

    struct Band {
        float targetDb = 0.0f;
        float appliedDb = 0.0f;
        Coefficients current{};
        Coefficients destination{};
        Coefficients from{};
        int32_t framesRemaining = 0;
        std::vector<FilterState> channels;
        std::vector<FilterState> fromChannels;
    };

    static Coefficients makePeak(double sampleRate, double frequency, float gainDb) noexcept;
    std::array<Band, kEqBandCount> bands_;
    double sampleRate_ = 0.0;
    int32_t rampFrames_ = 1;
};

}  // namespace howl
