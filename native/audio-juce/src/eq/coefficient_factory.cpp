#include "howl/dsp/eq/coefficient_factory.h"

#include "howl/dsp/graphic_eq.h"

#include <cmath>

namespace howl {

BiquadCoefficients makeParametricFilter(double sampleRate, const ParametricBand& band) noexcept {
    if (!std::isfinite(sampleRate) || !isValidParametricBand(band) ||
        band.frequencyHz >= sampleRate * 0.5 || band.gainDb == 0.0) {
        return {};
    }
    BiquadCoefficients c;
    switch (band.type) {
        case ParametricFilterType::Peak:
            c = makePeakCoefficients(sampleRate, band.frequencyHz, band.gainDb, band.q);
            break;
        case ParametricFilterType::LowShelf:
            c = makeLowShelfCoefficients(sampleRate, band.frequencyHz, band.gainDb, band.q);
            break;
        case ParametricFilterType::HighShelf:
            c = makeHighShelfCoefficients(sampleRate, band.frequencyHz, band.gainDb, band.q);
            break;
        default:
            return {};
    }
    // QA-FINDING: a band this close to the stability wall is replaced with silence-as-identity
    // (exact bypass), not with a clamped stable filter. That is not the clipping bug.
    // Q of 0 and frequencies at or above Nyquist never get here: validation and the
    // Nyquist test above already returned identity.
    if (std::abs(c.a2) >= 1.0 || 1.0 + c.a1 + c.a2 <= 0.0 || 1.0 - c.a1 + c.a2 <= 0.0) {
        return {};
    }
    return c;
}

BiquadCoefficients GraphicEq::responseCoefficients(
    double sampleRate, std::size_t band, float gainDb) noexcept {
    if (band >= kBandCentersHz.size() || kBandCentersHz[band] >= sampleRate * 0.5 || gainDb == 0.0f) {
        return {};
    }
    const auto [mix, a1, a2] = makePeak(sampleRate, kBandCentersHz[band], gainDb);
    return {1.0 + mix, a1, a2 - mix, a1, a2};
}

GraphicEq::Coefficients GraphicEq::makePeak(
    double sampleRate, double frequency, float gainDb) noexcept {
    return makeGraphicPeakResidual(sampleRate, frequency, gainDb);
}

}  // namespace howl
