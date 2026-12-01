#include "howl/dsp/process_graph.h"
#include "limit_checks.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace {

float peakOf(const std::vector<float>& samples) {
    float peak = 0.0f;
    for (float sample : samples) peak = std::max(peak, std::abs(sample));
    return peak;
}

}  // namespace

// A full-scale impulse through every graphic band at +12 dB, plus preamp,
// has to stay inside full scale because the trim follows the impulse peak.
TEST(EqRepair, HeadroomBoundsStackedFullScaleImpulse) {
    for (double rate : {44100.0, 48000.0}) {
        howl::ProcessGraph graph;
        graph.prepare(rate, 512, 2);
        howl::DspSettings settings{};
        settings.autoHeadroom = true;
        settings.preampDb = 12.0f;
        settings.bandsDb.fill(12.0f);
        ASSERT_TRUE(graph.applyDspSettings(settings));

        std::vector<float> block(512 * 2, 0.0f);
        for (int i = 0; i < 8; ++i) graph.process(block.data(), 512, 2);

        block[0] = block[1] = 1.0f;
        graph.process(block.data(), 512, 2);
        float peak = peakOf(block);
        int nonfinite = 0;
        for (float sample : block) {
            if (!std::isfinite(sample)) ++nonfinite;
        }
        const int allowed = static_cast<int>(
            (howl::EqParams::kLimiterReleaseSeconds + howl::EqParams::kLimiterLookaheadSeconds) * rate);
        int elapsed = 0;
        int recoveredAt = graph.limiterGain() == 1.0f ? 0 : -1;
        while (elapsed < allowed + 4096 && recoveredAt < 0) {
            std::fill(block.begin(), block.end(), 0.0f);
            graph.process(block.data(), 512, 2);
            elapsed += 512;
            for (float sample : block) {
                if (!std::isfinite(sample)) ++nonfinite;
                peak = std::max(peak, std::abs(sample));
            }
            if (graph.limiterGain() == 1.0f) recoveredAt = elapsed;
        }
        const double recoveryMs = recoveredAt < 0 ? -1.0 : 1000.0 * recoveredAt / rate;
        std::cout << "EqRepair.HeadroomBoundsStackedFullScaleImpulse rate=" << rate
                  << " samplePeak=" << peak << " nonfinite=" << nonfinite
                  << " recoveryMs=" << recoveryMs << " allowedSamples=" << allowed
                  << " gain=" << graph.limiterGain() << '\n';
        EXPECT_LE(peak, 1.0f) << rate;
        EXPECT_EQ(nonfinite, 0) << rate;
        EXPECT_GE(recoveredAt, 0) << rate;
        EXPECT_LE(recoveredAt, allowed) << rate;
    }
}

// The limiter may engage. It must not clip, flat-top, or throw the tone pair.
TEST(EqRepair, HeadroomBoundsTheMixedSignalWithTheLimiter) {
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

    howl::TruePeakLimiter meter;
    meter.prepare(44100.0, 256, 2);
    howl::test::LimitStats stats;
    for (int block = 0; block < 200; ++block) {
        std::vector<float> buf(256 * 2);
        for (int frame = 0; frame < 256; ++frame) {
            const int offset = block * 256 + frame;
            const double t = 2.0 * std::numbers::pi * offset / 44100.0;
            const float sample = offset % 997 == 0 ? 0.99f
                : static_cast<float>(0.49 * (std::sin(500.0 * t) + std::sin(1300.0 * t)));
            buf[static_cast<std::size_t>(2 * frame)] = sample;
            buf[static_cast<std::size_t>(2 * frame + 1)] = -0.5f * sample;
        }
        graph.process(buf.data(), 256, 2);
        if (block < 80) continue;
        howl::test::accumulateLimitStats(stats, meter, buf.data(), 256, 2, graph.truePeakCeiling());
    }
    const double imd = howl::test::smpteImdPercent(settings, 44100.0);
    std::cout << "EqRepair.HeadroomBoundsTheMixedSignalWithTheLimiter samplePeak=" << stats.samplePeak
              << " truePeak=" << stats.truePeak << " flatRun=" << stats.flatRun
              << " imdPercent=" << imd << '\n';
    EXPECT_EQ(stats.aboveFullScale, 0);
    EXPECT_EQ(stats.nonfinite, 0);
    EXPECT_LE(stats.truePeak, 1.0f);
    EXPECT_LT(stats.flatRun, 3);
    EXPECT_LT(imd, 1.0);
}

// Coefficient blends of two stable shelves can ring far above either endpoint.
// The ramp crossfades the finished filters instead.
TEST(EqRepair, ShelfMorphStaysNearTheEndpointGain) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 256, 2);
    howl::DspSettings settings{};
    settings.mode = howl::EqMode::Parametric;
    settings.parametricBandCount = 1;
    settings.parametricBands[0] = {howl::ParametricFilterType::LowShelf, 12000, 12, 10};
    ASSERT_TRUE(graph.applyDspSettings(settings));

    std::vector<float> block(256 * 2, 0.0f);
    for (int i = 0; i < 20; ++i) graph.process(block.data(), 256, 2);

    auto impulsePeak = [&]() {
        float peak = 0.0f;
        for (int i = 0; i < 8; ++i) {
            std::fill(block.begin(), block.end(), 0.0f);
            if (i == 0) block[0] = block[1] = 0.25f;
            graph.process(block.data(), 256, 2);
            peak = std::max(peak, peakOf(block));
        }
        return peak;
    };
    const float settled = impulsePeak();

    settings.parametricBands[0] = {howl::ParametricFilterType::LowShelf, 40, -12, 10};
    ASSERT_TRUE(graph.applyDspSettings(settings));
    const float morph = impulsePeak();
    // A linear blend of this pair peaked near 41 dB, about 28 times the +12 dB shelf.
    EXPECT_GT(settled, 0.25f);
    EXPECT_LT(morph, settled * 8.0f);
}

TEST(EqRepair, ExplicitChannelMismatchLeavesTheBufferUntouched) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 256, 1);
    ASSERT_TRUE(graph.setEqBandGainDb(5, 12.0f));
    std::vector<float> buf(256 * 2, 0.0f);
    for (int i = 0; i < 256; ++i) {
        buf[static_cast<std::size_t>(i * 2)] = 0.2f * std::sin(2.0 * std::numbers::pi * i / 48.0);
    }
    const auto original = buf;
    for (int block = 0; block < 4; ++block) graph.process(buf.data(), 256, 2);
    EXPECT_EQ(buf, original);
}

TEST(EqRepair, MatchingMonoChannelCountStillProcesses) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 64, 1);
    ASSERT_TRUE(graph.setTargetGainDb(-6.0f));
    float sample = 1.0f;
    for (int i = 0; i < 2000; ++i) {
        sample = 1.0f;
        graph.process(&sample, 1, 1);
    }
    EXPECT_NEAR(sample, std::pow(10.0f, -6.0f / 20.0f), 1.0e-5f);
}

TEST(EqRepair, SplitsBlocksLargerThanThePreparedMaximum) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 64, 2);
    ASSERT_TRUE(graph.setTargetGainDb(-6.0f));
    std::vector<float> buf(128 * 2, 1.0f);
    for (int i = 0; i < 20; ++i) {
        std::fill(buf.begin(), buf.end(), 1.0f);
        graph.process(buf.data(), 128, 2);
    }
    EXPECT_NEAR(buf.back(), std::pow(10.0f, -6.0f / 20.0f), 1.0e-5f);
}

TEST(EqRepair, RejectsAnAbsurdBlockLength) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 64, 2);
    ASSERT_TRUE(graph.setTargetGainDb(-6.0f));
    std::vector<float> buf(4000 * 2, 0.5f);
    const auto original = buf;
    graph.process(buf.data(), 4000, 2);
    EXPECT_EQ(buf, original);
}

TEST(EqRepair, RejectsNonFiniteParametricSettings) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 128, 2);
    howl::DspSettings settings{};
    settings.mode = howl::EqMode::Parametric;
    settings.parametricBandCount = 1;
    settings.parametricBands[0] = {howl::ParametricFilterType::Peak, 1000, 6, 1};
    ASSERT_TRUE(graph.applyDspSettings(settings));
    settings.parametricBands[0].frequencyHz = std::numeric_limits<double>::infinity();
    EXPECT_FALSE(graph.applyDspSettings(settings));
    settings.parametricBands[0].frequencyHz = 1000;
    settings.preampDb = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(graph.applyDspSettings(settings));
}
