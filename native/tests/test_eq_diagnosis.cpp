#include "howl/dsp/playback_process.h"
#include "howl/dsp/process_graph.h"
#include "howl/engine.h"
#include "limit_checks.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <type_traits>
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
        graph.process(buf.data(), kBlock, 2);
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
        graph.process(buf.data(), 256, 2);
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

// Opt-out. autoHeadroom is forced off, so a 0 dBFS 500 Hz sine through every
// graphic band at +12 dB leaves the graph at about +18.4 dB.
TEST(EqDiagnosis, Optout_AutoHeadroomFalse_ExceedsFullScale) {
    for (double rate : {44100.0, 48000.0}) {
        const ClipStats stats = measureFullScaleStackedBoost(rate);
        EXPECT_EQ(stats.nonfinite, 0) << rate;
        EXPECT_GT(stats.peak, 8.0f) << rate;
        EXPECT_GT(stats.clipped, stats.frames * 9 / 10) << rate;
    }
}

// Preamp is included, so the limiter is allowed to work. Ruling 2, plus THD.
TEST(EqDiagnosis, AutoHeadroomHoldsTheSteadySine) {
    constexpr double kRate = 48000.0;
    howl::ProcessGraph graph;
    graph.prepare(kRate, 512, 2);
    howl::DspSettings settings{};
    settings.autoHeadroom = true;
    settings.preampDb = 12.0f;
    settings.bandsDb.fill(12.0f);
    ASSERT_TRUE(graph.applyDspSettings(settings));
    howl::TruePeakLimiter meter;
    meter.prepare(kRate, 512, 2);
    howl::test::LimitStats stats;
    for (int block = 0; block < 40; ++block) {
        std::vector<float> buf(512 * 2);
        for (int i = 0; i < 512; ++i) {
            const float s = std::sin(2.0 * std::numbers::pi * (block * 512 + i) * 500.0 / kRate);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = s;
        }
        graph.process(buf.data(), 512, 2);
        howl::test::accumulateLimitStats(stats, meter, buf.data(), 512, 2, graph.truePeakCeiling());
    }
    howl::ProcessGraph tone;
    tone.prepare(kRate, 512, 2);
    ASSERT_TRUE(tone.applyDspSettings(settings));
    constexpr int kMeasure = 48 * 80;
    std::vector<float> measured;
    measured.reserve(static_cast<std::size_t>(kMeasure));
    int rendered = 0;
    while (static_cast<int>(measured.size()) < kMeasure) {
        std::vector<float> buf(512 * 2);
        for (int i = 0; i < 512; ++i) {
            const double t = static_cast<double>(rendered++) / kRate;
            const float sample = std::sin(2.0 * std::numbers::pi * 1000.0 * t);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = sample;
        }
        tone.process(buf.data(), 512, 2);
        if (rendered <= static_cast<int>(kRate)) continue;
        for (int i = 0; i < 512 && static_cast<int>(measured.size()) < kMeasure; ++i) {
            measured.push_back(buf[static_cast<std::size_t>(i * 2)]);
        }
    }
    double harmonic = 0.0;
    for (int k = 2; k <= 8; ++k) harmonic += howl::test::correlationPower(measured, 1000.0 * k, kRate);
    const double fundamental = howl::test::correlationPower(measured, 1000.0, kRate);
    const double thd = std::sqrt(harmonic / fundamental);
    const double imd = howl::test::smpteImdPercent(settings, kRate);
    std::cout << "EqDiagnosis.AutoHeadroomHoldsTheSteadySine samplePeak=" << stats.samplePeak
              << " truePeak=" << stats.truePeak << " flatRun=" << stats.flatRun
              << " imdPercent=" << imd << " thd=" << thd << '\n';
    EXPECT_EQ(stats.aboveFullScale, 0);
    EXPECT_EQ(stats.nonfinite, 0);
    EXPECT_LE(stats.truePeak, 1.0f);
    EXPECT_LT(stats.flatRun, 3);
    EXPECT_LT(imd, 1.0);
    EXPECT_LT(thd, 0.01);
}

// The limiter may engage on this mixed signal. It must not clip or flat-top.
TEST(EqDiagnosis, HeadroomKeepsMixedSignalBelowCeiling) {
    constexpr double kRate = 44100.0;
    howl::ProcessGraph graph;
    graph.prepare(kRate, 256, 2);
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
    meter.prepare(kRate, 256, 2);
    howl::test::LimitStats stats;
    for (int block = 0; block < 400; ++block) {
        std::vector<float> buf(256 * 2);
        for (int frame = 0; frame < 256; ++frame) {
            const int offset = block * 256 + frame;
            const double t = 2.0 * std::numbers::pi * offset / kRate;
            const float sample = offset % 997 == 0 ? 0.99f
                : static_cast<float>(0.49 * (std::sin(500.0 * t) + std::sin(1300.0 * t)));
            buf[static_cast<std::size_t>(2 * frame)] = sample;
            buf[static_cast<std::size_t>(2 * frame + 1)] = -0.5f * sample;
        }
        graph.process(buf.data(), 256, 2);
        if (block < 80) continue;
        howl::test::accumulateLimitStats(stats, meter, buf.data(), 256, 2, graph.truePeakCeiling());
    }
    const double imd = howl::test::smpteImdPercent(settings, kRate);
    std::cout << "EqDiagnosis.HeadroomKeepsMixedSignalBelowCeiling samplePeak=" << stats.samplePeak
              << " truePeak=" << stats.truePeak << " flatRun=" << stats.flatRun
              << " imdPercent=" << imd << '\n';
    EXPECT_EQ(stats.aboveFullScale, 0);
    EXPECT_EQ(stats.nonfinite, 0);
    EXPECT_LE(stats.truePeak, 1.0f);
    EXPECT_LT(stats.flatRun, 3);
    EXPECT_LT(imd, 1.0);
}

// Legacy 2-arg process() assumes the channel count from prepare(). A stereo
// layout after a mono prepare is walked as mono.
TEST(EqDiagnosis, Legacy2Arg_MonoAssumesPreparedChannels) {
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
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
        graph.process(buf.data(), 256);
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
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
            graph.process(buf.data(), 512, 2);
        }
        EXPECT_TRUE(std::all_of(buf.begin(), buf.end(), [](float s) { return std::isfinite(s); }));
        constexpr int kIters = 200;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < kIters; ++i) {
            restore();
            graph.process(buf.data(), 512, 2);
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

double harmonicPower(const std::vector<float>& samples, double frequency, double rate) {
    double real = 0.0;
    double imag = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double phase = 2.0 * std::numbers::pi * frequency * static_cast<double>(i) / rate;
        real += samples[i] * std::cos(phase);
        imag += samples[i] * std::sin(phase);
    }
    return real * real + imag * imag;
}

// Engine setters, every graphic band at +12 dB, full-scale sine.
TEST(EqDiagnosis, EngineSettersKeepFullScaleStackedSineClean) {
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 512;
    constexpr double kFrequency = 500.0;
    auto engine = howl::Engine::create();
    ASSERT_EQ(engine->preparePlaybackGraph(kRate, kBlock, 2), howl::Status::Ok);
    ASSERT_EQ(engine->setPreampGainDb(0.0f), howl::Status::Ok);
    for (int band = 0; band < static_cast<int>(howl::kEqBandCount); ++band) {
        ASSERT_EQ(engine->setEqBandGainDb(band, 12.0f), howl::Status::Ok);
    }

    float peak = 0.0f;
    int clipped = 0;
    int frames = 0;
    // 500 Hz at 48 kHz is 96 samples per cycle. 50 cycles keep every harmonic
    // on a bin, so the fundamental does not leak into the THD sum.
    constexpr int kMeasure = 96 * 50;
    std::vector<float> measured;
    measured.reserve(static_cast<std::size_t>(kMeasure));
    int rendered = 0;
    for (int block = 0; measured.size() < static_cast<std::size_t>(kMeasure); ++block) {
        std::vector<float> buf(static_cast<std::size_t>(kBlock * 2));
        for (int i = 0; i < kBlock; ++i) {
            const double t = static_cast<double>(rendered) / kRate;
            const float s = std::sin(2.0 * std::numbers::pi * kFrequency * t);
            buf[static_cast<std::size_t>(i * 2)] = buf[static_cast<std::size_t>(i * 2 + 1)] = s;
            ++rendered;
        }
        engine->processPlaybackBlock(buf.data(), kBlock);
        for (int i = 0; i < kBlock; ++i) {
            const float s = buf[static_cast<std::size_t>(i * 2)];
            ASSERT_TRUE(std::isfinite(s));
            peak = std::max(peak, std::abs(s));
            if (std::abs(s) > 1.0f) ++clipped;
            ++frames;
            // One second of settle, then an integer number of cycles.
            if (rendered > static_cast<int>(kRate) &&
                measured.size() < static_cast<std::size_t>(kMeasure)) {
                measured.push_back(s);
            }
        }
    }
    double harmonic = 0.0;
    for (int k = 2; k <= 8; ++k) {
        harmonic += harmonicPower(measured, kFrequency * k, kRate);
    }
    const double fundamental = harmonicPower(measured, kFrequency, kRate);
    const double thd = std::sqrt(harmonic / fundamental);
    std::cout << "EqDiagnosis.EngineSettersKeepFullScaleStackedSineClean peak=" << peak
              << " clipped=" << clipped << " frames=" << frames << " thd=" << thd << '\n';
    EXPECT_LE(peak, 1.0f);
    EXPECT_EQ(clipped, 0);
    EXPECT_LT(thd, 0.001);
}

TEST(EqDiagnosis, MismatchedChannelCountLeavesTheBufferUnchanged) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 256, 1);
    ASSERT_TRUE(graph.setEqBandGainDb(5, 12.0f));
    std::vector<float> buf(256 * 2, 0.0f);
    for (int i = 0; i < 256; ++i) {
        buf[static_cast<std::size_t>(i * 2)] =
            0.2f * std::sin(2.0 * std::numbers::pi * i / 48.0);
    }
    const auto original = buf;
    graph.process(buf.data(), 256, 2);
    EXPECT_EQ(buf, original);
}

TEST(EqDiagnosis, PlaybackBufferEntryUsesThreeArgumentProcess) {
    static_assert(std::is_same_v<
                  decltype(&howl::processPlaybackBuffer),
                  void (*)(howl::ProcessGraph&, float*, int32_t, int32_t)>);

    std::ifstream source{HOWL_OBOE_OUTPUT};
    ASSERT_TRUE(source.is_open()) << HOWL_OBOE_OUTPUT;
    std::ostringstream text;
    text << source.rdbuf();
    const std::string body = text.str();
    EXPECT_NE(body.find("processPlaybackBuffer("), std::string::npos);
    EXPECT_EQ(body.find("->process("), std::string::npos);

    howl::ProcessGraph graph;
    graph.prepare(48000.0, 64, 1);
    ASSERT_TRUE(graph.setEqBandGainDb(5, 12.0f));
    std::vector<float> buf(64 * 2, 0.25f);
    const auto original = buf;
    howl::processPlaybackBuffer(graph, buf.data(), 64, 2);
    EXPECT_EQ(buf, original);
}

TEST(EqDiagnosis, MonoThreeArgumentProcessBoostsThePreparedChannel) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, 256, 1);
    ASSERT_TRUE(graph.setEqBandGainDb(5, 12.0f));
    double inputEnergy = 0.0;
    double outputEnergy = 0.0;
    for (int block = 0; block < 40; ++block) {
        std::vector<float> buf(256);
        for (int i = 0; i < 256; ++i) {
            const double t = (block * 256 + i) / 48000.0;
            buf[static_cast<std::size_t>(i)] =
                0.2f * std::sin(2.0 * std::numbers::pi * 1000.0 * t);
            if (block >= 20) inputEnergy += buf[static_cast<std::size_t>(i)] * buf[static_cast<std::size_t>(i)];
        }
        graph.process(buf.data(), 256, 1);
        if (block < 20) continue;
        for (float sample : buf) {
            ASSERT_TRUE(std::isfinite(sample));
            outputEnergy += sample * sample;
        }
    }
    const double gain = std::sqrt(outputEnergy / inputEnergy);
    EXPECT_NEAR(gain, 3.981, 0.05);
}
