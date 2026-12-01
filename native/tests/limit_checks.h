#pragma once

#include "howl/dsp/eq/headroom.h"
#include "howl/dsp/graphic_eq.h"
#include "howl/dsp/parametric_filter.h"
#include "howl/dsp/process_graph.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace howl::test {

inline double correlationPower(const std::vector<float>& samples, double frequency, double rate) {
    double real = 0.0;
    double imag = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * frequency * static_cast<double>(i) / rate;
        real += samples[i] * std::cos(phase);
        imag += samples[i] * std::sin(phase);
    }
    return real * real + imag * imag;
}

inline int longestRunNear(const std::vector<float>& samples, float ceiling) {
    int best = 0;
    int run = 0;
    for (float sample : samples) {
        if (std::abs(std::abs(sample) - ceiling) <= 1.0e-4f) {
            ++run;
            best = std::max(best, run);
        } else {
            run = 0;
        }
    }
    return best;
}

inline double eqMagnitudePeakDb(const DspSettings& settings, double rate) {
    std::array<BiquadCoefficients, kEqBandCount> filters{};
    if (settings.mode == EqMode::Graphic) {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            filters[i] = GraphicEq::responseCoefficients(rate, i, settings.bandsDb[i]);
        }
    } else {
        for (unsigned i = 0; i < settings.parametricBandCount; ++i) {
            filters[i] = makeParametricFilter(rate, settings.parametricBands[i]);
        }
    }
    const double nyquist = rate * 0.5;
    double peak = 1.0e-12;
    auto consider = [&](double hz) {
        if (hz < 0.0 || hz > nyquist || !std::isfinite(hz)) return;
        double magnitude = 1.0;
        for (const auto& filter : filters) {
            if (filter != BiquadCoefficients{}) magnitude *= filter.magnitude(rate, hz);
        }
        peak = std::max(peak, magnitude);
    };
    consider(0.0);
    consider(nyquist);
    for (int i = 1; i < 4000; ++i) consider(nyquist * i / 4000.0);
    for (double center : EqParams::kGraphicCentersHz) consider(center);
    for (unsigned i = 0; i < settings.parametricBandCount; ++i) {
        consider(settings.parametricBands[i].frequencyHz);
    }
    return 20.0 * std::log10(peak);
}

inline double smpteImdPercent(const DspSettings& settings, double rate) {
    // Whole cycles of 60 Hz, 7 kHz, and the ±60/±120 sidebands, so a linear
    // tone pair does not leak into the sideband bins.
    const int block = rate > 46000.0 ? 240 : 245;
    const int measureSamples = rate > 46000.0 ? 2400 : 2205;
    ProcessGraph graph;
    graph.prepare(rate, block, 2);
    if (!graph.applyDspSettings(settings)) return 1.0e6;
    const int settle = std::max(1, static_cast<int>(rate * 0.20 / block));
    const int measure = measureSamples / block;
    std::vector<float> left;
    left.reserve(static_cast<std::size_t>(measure * block));
    for (int index = 0; index < settle + measure; ++index) {
        std::vector<float> buf(static_cast<std::size_t>(block * 2));
        for (int i = 0; i < block; ++i) {
            const double t = (index * block + i) / rate;
            const float sample = static_cast<float>(
                0.40 * std::sin(2.0 * std::numbers::pi * 60.0 * t) +
                0.10 * std::sin(2.0 * std::numbers::pi * 7000.0 * t));
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = sample;
        }
        graph.process(buf.data(), block, 2);
        if (index < settle) continue;
        for (int i = 0; i < block; ++i) left.push_back(buf[static_cast<std::size_t>(i * 2)]);
    }
    const double carrier = correlationPower(left, 7000.0, rate);
    const double side = correlationPower(left, 6940.0, rate) + correlationPower(left, 7060.0, rate) +
                        correlationPower(left, 6880.0, rate) + correlationPower(left, 7120.0, rate);
    if (!(carrier > 0.0)) return 1.0e6;
    return 100.0 * std::sqrt(side / carrier);
}

struct LimitStats {
    float samplePeak = 0.0f;
    float truePeak = 0.0f;
    int flatRun = 0;
    int openFlatRun = 0;
    int nonfinite = 0;
    int aboveFullScale = 0;
};

inline void accumulateLimitStats(LimitStats& stats, TruePeakLimiter& meter, const float* interleaved,
                                 int frames, int channels, float ceiling) {
    stats.truePeak = std::max(stats.truePeak, meter.scanTruePeak(interleaved, frames));
    for (int frame = 0; frame < frames; ++frame) {
        const float sample = interleaved[static_cast<std::size_t>(frame * channels)];
        if (!std::isfinite(sample)) {
            ++stats.nonfinite;
            stats.openFlatRun = 0;
            continue;
        }
        stats.samplePeak = std::max(stats.samplePeak, std::abs(sample));
        if (std::abs(sample) > 1.0f) ++stats.aboveFullScale;
        const float magnitude = std::abs(sample);
        if (std::abs(magnitude - ceiling) <= 1.0e-4f || std::abs(magnitude - 1.0f) <= 1.0e-4f) {
            ++stats.openFlatRun;
            stats.flatRun = std::max(stats.flatRun, stats.openFlatRun);
        } else {
            stats.openFlatRun = 0;
        }
    }
}

}  // namespace howl::test
