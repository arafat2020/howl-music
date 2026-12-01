#include "howl/dsp/graphic_eq.h"
#include "howl/dsp/process_graph.h"
#include "howl/engine.h"
#include "limit_checks.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <vector>

namespace {

double cascadeDb(double rate, const std::array<float, howl::kEqBandCount>& gains, double hz) {
    double magnitude = 1.0;
    for (std::size_t band = 0; band < gains.size(); ++band) {
        const auto filter = howl::GraphicEq::responseCoefficients(rate, band, gains[band]);
        if (filter != howl::BiquadCoefficients{}) magnitude *= filter.magnitude(rate, hz);
    }
    return 20.0 * std::log10(std::max(magnitude, 1.0e-12));
}

double loudestHz(double rate, const std::array<float, howl::kEqBandCount>& gains) {
    const double nyquist = rate * 0.5;
    double best = -1.0e9;
    double hzAt = 0.0;
    for (int i = 0; i <= 4000; ++i) {
        const double hz = nyquist * i / 4000.0;
        const double level = cascadeDb(rate, gains, hz);
        if (level > best) {
            best = level;
            hzAt = hz;
        }
    }
    return hzAt;
}

float settledSineDb(howl::ProcessGraph& graph, double rate, double hz, float amplitude) {
    float peak = 0.0f;
    constexpr int kBlock = 256;
    for (int block = 0; block < 60; ++block) {
        std::vector<float> buf(kBlock * 2);
        for (int i = 0; i < kBlock; ++i) {
            const double t = (block * kBlock + i) / rate;
            const float sample = amplitude * std::sin(2.0 * std::numbers::pi * hz * t);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = sample;
        }
        graph.process(buf.data(), kBlock, 2);
        if (block < 30) continue;
        for (int i = 0; i < kBlock; ++i) {
            peak = std::max(peak, std::abs(buf[static_cast<std::size_t>(i * 2)]));
        }
    }
    return 20.0f * std::log10(std::max(peak / amplitude, 1.0e-12f));
}

}  // namespace

TEST(EqHeadroomLevel, AllCutTrimIsZero) {
    for (double rate : {44100.0, 48000.0}) {
        howl::ProcessGraph graph;
        graph.prepare(rate, 256, 2);
        howl::DspSettings settings{};
        settings.autoHeadroom = true;
        settings.bandsDb.fill(-12.0f);
        ASSERT_TRUE(graph.applyDspSettings(settings));
        std::vector<float> buf(256 * 2, 0.0f);
        graph.process(buf.data(), 256, 2);
        const float trim = graph.headroomAttenuationDb();
        std::cout << "EqHeadroomLevel.AllCutTrimIsZero rate=" << rate << " trimDb=" << trim << '\n';
        EXPECT_NEAR(trim, 0.0f, 0.1f) << rate;
    }
}

TEST(EqHeadroomLevel, AllBoostLosesUnderHalfDbAtTheResponsePeak) {
    for (double rate : {44100.0, 48000.0}) {
        std::array<float, howl::kEqBandCount> gains{};
        gains.fill(12.0f);
        const double hz = loudestHz(rate, gains);
        const double analytic = cascadeDb(rate, gains, hz);
        howl::ProcessGraph graph;
        graph.prepare(rate, 256, 2);
        howl::DspSettings settings{};
        settings.autoHeadroom = true;
        settings.bandsDb = gains;
        ASSERT_TRUE(graph.applyDspSettings(settings));
        const double rendered = settledSineDb(graph, rate, hz, 0.2f);
        // A 0 dBFS sine at the response peak. Magnitude trim should leave it
        // within 0.5 dB of full scale, not several dB down.
        const double lossBelowFullScale = -rendered;
        std::cout << "EqHeadroomLevel.AllBoostLosesUnderHalfDbAtTheResponsePeak rate=" << rate
                  << " hz=" << hz << " analyticDb=" << analytic << " renderedDb=" << rendered
                  << " lossBelowFullScaleDb=" << lossBelowFullScale
                  << " trimDb=" << graph.headroomAttenuationDb() << '\n';
        EXPECT_LT(lossBelowFullScale, 0.5) << rate;
    }
}

TEST(EqHeadroomLevel, RaisingPreampRaisesOutput) {
    constexpr double kRate = 48000.0;
    std::array<float, howl::kEqBandCount> gains{};
    gains.fill(12.0f);
    const double hz = loudestHz(kRate, gains);
    auto level = [&](float preamp) {
        howl::ProcessGraph graph;
        graph.prepare(kRate, 256, 2);
        howl::DspSettings settings{};
        settings.autoHeadroom = true;
        settings.preampDb = preamp;
        settings.bandsDb = gains;
        EXPECT_TRUE(graph.applyDspSettings(settings));
        return settledSineDb(graph, kRate, hz, 0.05f);
    };
    const double quiet = level(0.0f);
    const double louder = level(6.0f);
    const double step = louder - quiet;
    std::cout << "EqHeadroomLevel.RaisingPreampRaisesOutput stepDb=" << step
              << " at0=" << quiet << " at6=" << louder << '\n';
    EXPECT_GT(step, 3.0);
}

TEST(EqHeadroomLevel, BassBoostStaysNearTheMagnitudeTrim) {
    constexpr double kRate = 48000.0;
    std::array<float, howl::kEqBandCount> gains{};
    gains[0] = gains[1] = gains[2] = 12.0f;
    howl::ProcessGraph graph;
    graph.prepare(kRate, 256, 2);
    howl::DspSettings settings{};
    settings.autoHeadroom = true;
    settings.bandsDb = gains;
    ASSERT_TRUE(graph.applyDspSettings(settings));
    const double rendered = settledSineDb(graph, kRate, 60.0, 0.2f);
    std::cout << "EqHeadroomLevel.BassBoostStaysNearTheMagnitudeTrim vsDryDb=" << rendered
              << " trimDb=" << graph.headroomAttenuationDb()
              << " analytic60Db=" << cascadeDb(kRate, gains, 60.0) << '\n';
    // Reported for QA. The low-band boost must not be pushed several dB under dry.
    EXPECT_GT(rendered, -1.0);
}

TEST(EqHeadroomLevel, FlatEnabledEqMatchesBypass) {
    auto engine = howl::Engine::create();
    ASSERT_EQ(engine->preparePlaybackGraph(48000.0, 256, 2), howl::Status::Ok);
    howl::EqState flat{};
    flat.preampDb = 0.0f;
    flat.bandsDb.fill(0.0f);
    ASSERT_EQ(engine->applyEqState(flat), howl::Status::Ok);

    std::vector<float> dry;
    std::vector<float> wet;
    for (int block = 0; block < 40; ++block) {
        std::vector<float> buf(256 * 2);
        for (int i = 0; i < 256; ++i) {
            const float sample = std::sin(2.0f * std::numbers::pi_v<float> * (block * 256 + i) / 48.0f);
            buf[static_cast<std::size_t>(i * 2)] = sample;
            buf[static_cast<std::size_t>(i * 2 + 1)] = -0.5f * sample;
        }
        dry.insert(dry.end(), buf.begin(), buf.end());
        engine->processPlaybackBlock(buf.data(), 256);
        wet.insert(wet.end(), buf.begin(), buf.end());
    }
    const int latency = engine->diagnostics().limiter_latency_frames;
    float maxDiff = 0.0f;
    ASSERT_GT(latency, 0);
    ASSERT_LT(latency * 2, static_cast<int>(wet.size()));
    for (std::size_t i = 0; i + static_cast<std::size_t>(latency * 2) < wet.size(); ++i) {
        ASSERT_TRUE(std::isfinite(wet[i]));
        maxDiff = std::max(maxDiff, std::abs(wet[i + static_cast<std::size_t>(latency * 2)] - dry[i]));
    }
    std::cout << "EqHeadroomLevel.FlatEnabledEqMatchesBypass maxDiff=" << maxDiff
              << " latencyFrames=" << latency << '\n';
    EXPECT_LE(maxDiff, 1.0e-6f);
}

TEST(EqHeadroomLevel, LimiterBlockCpuP99) {
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 512;
    howl::ProcessGraph graph;
    graph.prepare(kRate, kBlock, 2);
    howl::DspSettings settings{};
    settings.autoHeadroom = true;
    settings.preampDb = 12.0f;
    settings.bandsDb.fill(12.0f);
    ASSERT_TRUE(graph.applyDspSettings(settings));
    std::vector<float> dry(kBlock * 2);
    for (int i = 0; i < kBlock; ++i) {
        const float sample = std::sin(2.0f * std::numbers::pi_v<float> * i / 48.0f);
        dry[static_cast<std::size_t>(i * 2)] = dry[static_cast<std::size_t>(i * 2 + 1)] = sample;
    }
    std::vector<float> buf(dry.size());
    for (int i = 0; i < 40; ++i) {
        buf = dry;
        graph.process(buf.data(), kBlock, 2);
    }
    constexpr int kIters = 400;
    std::vector<double> micros;
    micros.reserve(kIters);
    for (int i = 0; i < kIters; ++i) {
        buf = dry;
        const auto start = std::chrono::steady_clock::now();
        graph.process(buf.data(), kBlock, 2);
        const auto stop = std::chrono::steady_clock::now();
        micros.push_back(std::chrono::duration<double, std::micro>(stop - start).count());
    }
    std::sort(micros.begin(), micros.end());
    const double p99 = micros[static_cast<std::size_t>(kIters * 99 / 100)];
    const double lookaheadMs = 1000.0 * graph.limiterLatencyFrames() / kRate;
    std::cout << "EqHeadroomLevel.LimiterBlockCpuP99 p99Us=" << p99
              << " lookaheadFrames=" << graph.limiterLatencyFrames()
              << " lookaheadMs=" << lookaheadMs << '\n';
    EXPECT_LT(p99, 100.0);
}

TEST(EqHeadroomLevel, LimiterStepToPlus6dBFS_TruePeakBounded) {
    for (double rate : {44100.0, 48000.0}) {
        howl::ProcessGraph graph;
        graph.prepare(rate, 512, 2);
        howl::DspSettings settings{};
        settings.autoHeadroom = true;
        settings.preampDb = 6.0f;
        ASSERT_TRUE(graph.applyDspSettings(settings));
        howl::test::ReferenceTruePeak4x meter;
        meter.prepare(2);
        float truePeak = 0.0f;
        int above = 0;
        std::vector<float> block(512 * 2, 0.0f);
        for (int i = 0; i < 8; ++i) {
            graph.process(block.data(), 512, 2);
            truePeak = std::max(truePeak, meter.process(block.data(), 512, 2));
        }
        std::fill(block.begin(), block.end(), 1.0f);
        for (int i = 0; i < 12; ++i) {
            graph.process(block.data(), 512, 2);
            truePeak = std::max(truePeak, meter.process(block.data(), 512, 2));
            for (float sample : block) {
                if (std::abs(sample) > 1.0f) ++above;
            }
            std::fill(block.begin(), block.end(), 1.0f);
        }
        std::cout << "EqHeadroomLevel.LimiterStepToPlus6dBFS_TruePeakBounded rate=" << rate
                  << " referenceTruePeak=" << truePeak << " above=" << above << '\n';
        EXPECT_EQ(above, 0) << rate;
        EXPECT_LE(truePeak, 1.0f) << rate;
    }
}

TEST(EqHeadroomLevel, LimiterReportedLatencyMatchesMeasuredDelay) {
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 256;
    howl::ProcessGraph graph;
    graph.prepare(kRate, kBlock, 2);
    howl::DspSettings settings{};
    settings.autoHeadroom = true;
    ASSERT_TRUE(graph.applyDspSettings(settings));
    constexpr int kBlocks = 16;
    std::vector<float> input(static_cast<std::size_t>(kBlocks * kBlock));
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    for (float& sample : input) sample = noise(rng);
    std::vector<float> output;
    output.reserve(input.size());
    for (int block = 0; block < kBlocks; ++block) {
        std::vector<float> buf(static_cast<std::size_t>(kBlock * 2));
        for (int i = 0; i < kBlock; ++i) {
            const float sample = input[static_cast<std::size_t>(block * kBlock + i)];
            buf[static_cast<std::size_t>(i * 2)] = sample;
            buf[static_cast<std::size_t>(i * 2 + 1)] = -0.5f * sample;
        }
        graph.process(buf.data(), kBlock, 2);
        for (int i = 0; i < kBlock; ++i) output.push_back(buf[static_cast<std::size_t>(i * 2)]);
    }
    const int reported = graph.limiterLatencyFrames();
    int bestLag = 0;
    double best = -1.0e300;
    const int maxLag = 400;
    for (int lag = 0; lag <= maxLag; ++lag) {
        double sum = 0.0;
        for (int i = 0; i + lag < static_cast<int>(output.size()); ++i) {
            sum += static_cast<double>(input[static_cast<std::size_t>(i)]) *
                   static_cast<double>(output[static_cast<std::size_t>(i + lag)]);
        }
        if (sum > best) {
            best = sum;
            bestLag = lag;
        }
    }
    std::cout << "EqHeadroomLevel.LimiterReportedLatencyMatchesMeasuredDelay reported=" << reported
              << " measured=" << bestLag << '\n';
    EXPECT_NEAR(bestLag, reported, 1);
}

TEST(EqHeadroomLevel, AutomationClicksStayUnderTwiceSineSlope) {
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 256;
    howl::ProcessGraph steady;
    steady.prepare(kRate, kBlock, 2);
    howl::DspSettings loud{};
    loud.autoHeadroom = true;
    loud.bandsDb.fill(12.0f);
    ASSERT_TRUE(steady.applyDspSettings(loud));
    float steadyDelta = 0.0f;
    float previous = 0.0f;
    for (int block = 0; block < 40; ++block) {
        std::vector<float> buf(static_cast<std::size_t>(kBlock * 2));
        for (int i = 0; i < kBlock; ++i) {
            const float sample = std::sin(2.0f * std::numbers::pi_v<float> * (block * kBlock + i) / 48.0f);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = sample;
        }
        steady.process(buf.data(), kBlock, 2);
        if (block < 8) continue;
        for (int i = 0; i < kBlock; ++i) {
            const float sample = buf[static_cast<std::size_t>(i * 2)];
            steadyDelta = std::max(steadyDelta, std::abs(sample - previous));
            previous = sample;
        }
    }
    howl::ProcessGraph graph;
    graph.prepare(kRate, kBlock, 2);
    howl::DspSettings settings{};
    settings.autoHeadroom = true;
    ASSERT_TRUE(graph.applyDspSettings(settings));
    std::mt19937 rng(11);
    std::uniform_int_distribution<int> bandPick(0, howl::kEqBandCount - 1);
    std::uniform_real_distribution<float> gainPick(-12.0f, 12.0f);
    float editDelta = 0.0f;
    previous = 0.0f;
    int samples = 0;
    int over = 0;
    const int editEvery = static_cast<int>(kRate * 0.010);
    for (int block = 0; block < 80; ++block) {
        if ((block * kBlock) % editEvery < kBlock) {
            settings.bandsDb[static_cast<std::size_t>(bandPick(rng))] = gainPick(rng);
            ASSERT_TRUE(graph.applyDspSettings(settings));
        }
        std::vector<float> buf(static_cast<std::size_t>(kBlock * 2));
        for (int i = 0; i < kBlock; ++i) {
            const float sample = std::sin(2.0f * std::numbers::pi_v<float> * (block * kBlock + i) / 48.0f);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = sample;
        }
        graph.process(buf.data(), kBlock, 2);
        for (int i = 0; i < kBlock; ++i) {
            const float sample = buf[static_cast<std::size_t>(i * 2)];
            const float delta = std::abs(sample - previous);
            if (block >= 4 && delta > 2.0f * steadyDelta) ++over;
            editDelta = std::max(editDelta, delta);
            previous = sample;
            ++samples;
        }
    }
    const double ratio = steadyDelta > 0.0f ? editDelta / steadyDelta : 0.0;
    std::cout << "EqHeadroomLevel.AutomationClicksStayUnderTwiceSineSlope ratio=" << ratio
              << " over=" << over << " steadyDelta=" << steadyDelta << '\n';
    EXPECT_GT(steadyDelta, 0.0f);
    EXPECT_LT(editDelta, 2.0f * steadyDelta);
    EXPECT_EQ(over, 0);
}
