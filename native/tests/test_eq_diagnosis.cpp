#include "howl/dsp/process_graph.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

namespace {

struct ClipStats {
    float peak = 0.0f;
    int frames = 0;
    int clipped = 0;
    int nonfinite = 0;
};

ClipStats measureFullScaleStackedBoost(double rate) {
    constexpr int kBlock = 512;
    howl::ProcessGraph graph;
    graph.prepare(rate, kBlock, 2);
    howl::DspSettings settings{};
    settings.bandsDb.fill(howl::EqParams::kBandMaxDb);
    settings.autoHeadroom = false;
    EXPECT_TRUE(graph.applyDspSettings(settings));

    ClipStats stats;
    constexpr int kSettle = 30;
    constexpr int kMeasure = 20;
    for (int block = 0; block < kSettle + kMeasure; ++block) {
        std::vector<float> buf(static_cast<std::size_t>(kBlock * 2));
        for (int i = 0; i < kBlock; ++i) {
            const double t = (static_cast<double>(block) * kBlock + i) / rate;
            const float s = std::sin(2.0 * std::numbers::pi * 500.0 * t);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = s;
        }
        graph.process(buf.data(), kBlock);
        if (block < kSettle) continue;
        for (int i = 0; i < kBlock; ++i) {
            const float s = buf[static_cast<std::size_t>(i * 2)];
            if (!std::isfinite(s)) ++stats.nonfinite;
            stats.peak = std::max(stats.peak, std::abs(s));
            if (std::abs(s) > 1.0f) ++stats.clipped;
            ++stats.frames;
        }
    }
    return stats;
}

}  // namespace

// The biquads are linear. A quiet stacked boost stays finite and well below full scale.
TEST(EqDiagnosis, QuietStackedBoostStaysLinearAndFinite) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 256, 2);
    howl::DspSettings settings{};
    settings.bandsDb.fill(12.0f);
    ASSERT_TRUE(graph.applyDspSettings(settings));

    float peak = 0.0f;
    for (int block = 0; block < 80; ++block) {
        std::vector<float> buf(256 * 2);
        for (int i = 0; i < 256; ++i) {
            const double t = (block * 256 + i) / 48000.0;
            const float s = 0.05f * std::sin(2.0 * std::numbers::pi * 500.0 * t);
            buf[static_cast<std::size_t>(i * 2)] = s;
            buf[static_cast<std::size_t>(i * 2 + 1)] = s;
        }
        graph.process(buf.data(), 256);
        if (block < 40) continue;
        for (int i = 0; i < 256; ++i) {
            const float s = buf[static_cast<std::size_t>(i * 2)];
            ASSERT_TRUE(std::isfinite(s));
            EXPECT_FLOAT_EQ(s, buf[static_cast<std::size_t>(i * 2 + 1)]);
            peak = std::max(peak, std::abs(s));
        }
    }
    // +18.4 dB on a 0.05 sine is about 0.416. It must not be clipping, and it must not be unity.
    EXPECT_GT(peak, 0.40f);
    EXPECT_LT(peak, 0.50f);
}

// Root cause, shipping default (autoHeadroom off). A 0 dBFS 500 Hz sine through every
// graphic band at +12 dB leaves the graph at about +18.4 dB. Hard-clipping that to
// [-1, 1] is about 40% THD. The musical requirement is peak <= 1.
TEST(EqDiagnosis, DefaultFullScaleStackedBoostExceedsFullScale) {
    for (double rate : {44100.0, 48000.0}) {
        const ClipStats stats = measureFullScaleStackedBoost(rate);
        EXPECT_EQ(stats.nonfinite, 0) << rate;
        EXPECT_GT(stats.peak, 8.0f) << rate;
        EXPECT_GT(stats.clipped, stats.frames * 9 / 10) << rate;
    }
}

// With the optional trim on, the same steady sine fits. The limiter is a separate path.
TEST(EqDiagnosis, AutoHeadroomHoldsTheSteadySine) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 512, 2);
    howl::DspSettings settings{};
    settings.autoHeadroom = true;
    settings.preampDb = 12.0f;
    settings.bandsDb.fill(12.0f);
    ASSERT_TRUE(graph.applyDspSettings(settings));
    float peak = 0.0f;
    for (int block = 0; block < 40; ++block) {
        std::vector<float> buf(512 * 2);
        for (int i = 0; i < 512; ++i) {
            const float s = std::sin(2.0 * std::numbers::pi * (block * 512 + i) * 500.0 / 48000.0);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = s;
        }
        graph.process(buf.data(), 512);
        if (block < 20) continue;
        for (float s : buf) peak = std::max(peak, std::abs(s));
    }
    EXPECT_LT(peak, 1.0f);
    EXPECT_GT(graph.headroomAttenuationDb(), 30.0f);
}

// The static magnitude estimate does not cover this mixed signal, so the sample
// guard pins the peak at the 0.999 ceiling.
TEST(EqDiagnosis, HeadroomLimiterPinsTheMixedSignal) {
    howl::ProcessGraph graph;
    graph.prepare(44100.0, 256, 2);
    howl::DspSettings settings{};
    settings.mode = howl::EqMode::Parametric;
    settings.autoHeadroom = true;
    settings.preampDb = 12.0f;
    settings.parametricBandCount = 3;
    settings.parametricBands[0] = {howl::ParametricFilterType::LowShelf, 200, -6, 0.8};
    settings.parametricBands[1] = {howl::ParametricFilterType::Peak, 1300, -8, 2};
    settings.parametricBands[2] = {howl::ParametricFilterType::HighShelf, 1600, 10, 1};
    ASSERT_TRUE(graph.applyDspSettings(settings));

    float peak = 0.0f;
    for (int block = 0; block < 400; ++block) {
        std::vector<float> buf(256 * 2);
        for (int frame = 0; frame < 256; ++frame) {
            const int offset = block * 256 + frame;
            const double t = 2.0 * std::numbers::pi * offset / 44100.0;
            const float sample = offset % 997 == 0 ? 0.99f
                : static_cast<float>(0.49 * (std::sin(500.0 * t) + std::sin(1300.0 * t)));
            buf[static_cast<std::size_t>(2 * frame)] = sample;
            buf[static_cast<std::size_t>(2 * frame + 1)] = -0.5f * sample;
        }
        graph.process(buf.data(), 256);
        if (block < 80) continue;
        for (int frame = 0; frame < 256; ++frame) {
            peak = std::max(peak, std::abs(buf[static_cast<std::size_t>(2 * frame)]));
        }
    }
    EXPECT_NEAR(peak, howl::EqParams::kLimiterCeiling, 1.0e-6f);
}

// Not the playback path (Oboe prepares the stream channel count). Proves what
// process() does when that count is wrong: one state walks the interleaved pair.
TEST(EqDiagnosis, MonoPrepareSmearsAStereoBuffer) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 256, 1);
    ASSERT_TRUE(graph.setEqBandGainDb(5, 12.0f));
    float maxRight = 0.0f;
    for (int block = 0; block < 40; ++block) {
        std::vector<float> buf(256 * 2);
        for (int i = 0; i < 256; ++i) {
            const double t = (block * 256 + i) / 48000.0;
            buf[static_cast<std::size_t>(i * 2)] = 0.2f * std::sin(2.0 * std::numbers::pi * 1000.0 * t);
            buf[static_cast<std::size_t>(i * 2 + 1)] = 0.0f;
        }
        graph.process(buf.data(), 256);
        for (int i = 0; i < 256; ++i) {
            maxRight = std::max(maxRight, std::abs(buf[static_cast<std::size_t>(i * 2 + 1)]));
        }
    }
    EXPECT_GT(maxRight, 0.05f);
}

TEST(EqDiagnosis, ActiveGraphicBlockIsFiniteAndBounded) {
    for (double rate : {44100.0, 48000.0}) {
        howl::ProcessGraph graph;
        graph.prepare(rate, 512, 2);
        howl::DspSettings settings{};
        settings.bandsDb.fill(12.0f);
        ASSERT_TRUE(graph.applyDspSettings(settings));
        std::vector<float> dry(512 * 2);
        for (int i = 0; i < 512; ++i) {
            dry[static_cast<std::size_t>(i * 2)] = dry[static_cast<std::size_t>(i * 2 + 1)] =
                0.2f * std::sin(2.0 * std::numbers::pi * i / 64.0);
        }
        std::vector<float> buf(dry.size());
        const auto restore = [&] {
            std::memcpy(buf.data(), dry.data(), dry.size() * sizeof(float));
        };
        for (int i = 0; i < 20; ++i) {
            restore();
            graph.process(buf.data(), 512);
        }
        EXPECT_TRUE(std::all_of(buf.begin(), buf.end(), [](float s) { return std::isfinite(s); }));
        constexpr int kIters = 200;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < kIters; ++i) {
            restore();
            graph.process(buf.data(), 512);
        }
        const double meanUs = std::chrono::duration<double, std::micro>(
                                  std::chrono::steady_clock::now() - t0)
                                  .count() /
            kIters;
        // Generous on purpose. Restoring the input is inside the timer.
        // The study machine at -O2, timing process() only, measured about 21 us median.
        EXPECT_LT(meanUs, 5000.0) << "rate=" << rate;
    }
}
