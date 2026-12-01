#include "howl/engine.h"
#include "limit_checks.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <iostream>
#include <new>
#include <numbers>
#include <thread>
#include <type_traits>

namespace {

thread_local std::size_t* allocationCount = nullptr;

void* trackedAllocate(std::size_t size) {
    if (allocationCount != nullptr) {
        ++*allocationCount;
    }
    if (void* allocation = std::malloc(size == 0 ? 1 : size)) {
        return allocation;
    }
    throw std::bad_alloc{};
}

class AllocationTracker {
public:
    explicit AllocationTracker(std::size_t& count) { allocationCount = &count; }
    ~AllocationTracker() { allocationCount = nullptr; }
};

constexpr int32_t kFrames = 256;
using Block = std::array<float, kFrames * 2>;

Block tone(int32_t block) {
    Block samples{};
    for (int32_t frame = 0; frame < kFrames; ++frame) {
        const auto angle = (block * kFrames + frame) * (2.0 * std::numbers::pi / 48.0);
        samples[2 * frame] = samples[2 * frame + 1] = static_cast<float>(0.02 * std::sin(angle));
    }
    return samples;
}

howl::EqState vShape() {
    return {-6.0f, {9.0f, 7.0f, 4.0f, 0.0f, -3.0f, -6.0f, -3.0f, 0.0f, 4.0f, 7.0f}};
}

}  // namespace

void* operator new(std::size_t size) { return trackedAllocate(size); }
void* operator new[](std::size_t size) { return trackedAllocate(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

static_assert(std::is_trivial_v<howl::EqState> && std::is_standard_layout_v<howl::EqState>);

TEST(EqState, BatchMatchesIndividualTargetsAndRejectsPartialInvalidUpdate) {
    howl::ProcessGraph batch;
    howl::ProcessGraph individual;
    batch.prepare(48000.0, kFrames, 2);
    individual.prepare(48000.0, kFrames, 2);
    const auto state = vShape();
    ASSERT_TRUE(batch.applyEqState(state));
    ASSERT_TRUE(individual.setTargetGainDb(state.preampDb));
    for (int32_t i = 0; i < static_cast<int32_t>(state.bandsDb.size()); ++i) {
        ASSERT_TRUE(individual.setEqBandGainDb(i, state.bandsDb[i]));
    }

    auto invalid = state;
    invalid.preampDb = 12.0f;
    invalid.bandsDb.back() = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(batch.applyEqState(invalid));

    for (int32_t i = 0; i < 16; ++i) {
        auto a = tone(i);
        auto b = a;
        batch.process(a.data(), kFrames, 2);
        individual.process(b.data(), kFrames, 2);
        EXPECT_EQ(a, b);
        if (i == 15) EXPECT_NE(a, tone(i));
    }
}

TEST(EqState, RampsPresetInAndBackToExactFlat) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, kFrames, 2);
    ASSERT_TRUE(graph.applyEqState(vShape()));

    float previous = tone(0).front();
    for (int32_t i = 0; i < 30; ++i) {
        if (i == 15) graph.resetEqToFlat();
        auto block = tone(i);
        const auto dry = block;
        graph.process(block.data(), kFrames, 2);
        for (int32_t frame = 0; frame < kFrames; ++frame) {
            EXPECT_LT(std::abs(block[2 * frame] - previous), 0.006f);
            previous = block[2 * frame];
        }
        if (i >= 19) EXPECT_EQ(block, dry);
    }

    // An active ramp advances by frames, independent of how a callback is split.
    howl::ProcessGraph split;
    split.prepare(48000.0, kFrames, 2);
    ASSERT_TRUE(split.applyEqState(vShape()));
    ASSERT_TRUE(graph.applyEqState(vShape()));
    for (int32_t i = 0; i < 5; ++i) {
        auto a = tone(i);
        auto b = a;
        graph.process(a.data(), kFrames, 2);
        split.process(b.data(), 120, 2);
        split.process(b.data() + 240, kFrames - 120, 2);
        EXPECT_NEAR(a.back(), b.back(), 1.0e-7f);
    }
}

TEST(EqState, ConcurrentUpdatesStayFiniteAndProcessDoesNotAllocate) {
    howl::ProcessGraph graph;
    graph.prepare(48000.0, kFrames, 2);
    ASSERT_TRUE(graph.applyEqState(vShape()));
    std::atomic<bool> processing{false};
    std::atomic<bool> valid{true};
    std::thread control([&] {
        while (!processing.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (int32_t i = 0; i < 12000; ++i) {
            auto state = vShape();
            state.preampDb = i % 2 == 0 ? 12.0f : -24.0f;
            for (auto& gain : state.bandsDb) gain = i % 2 == 0 ? -12.0f : 12.0f;
            if (!graph.applyEqState(state)) {
                valid.store(false, std::memory_order_relaxed);
            }
        }
    });

    std::size_t allocations = 0;
    processing.store(true, std::memory_order_release);
    for (int32_t i = 0; i < 1500; ++i) {
        auto block = tone(i);
        {
            AllocationTracker track(allocations);
            graph.process(block.data(), kFrames, 2);
        }
        EXPECT_TRUE(std::all_of(block.begin(), block.end(), [](float x) {
            return std::isfinite(x) && std::abs(x) < 100.0f;
        }));
    }
    control.join();
    EXPECT_TRUE(valid.load(std::memory_order_relaxed));
    EXPECT_EQ(allocations, 0u);

    graph.resetEqToFlat();
    for (int32_t i = 0; i < 5; ++i) {
        auto block = tone(i);
        graph.process(block.data(), kFrames, 2);
        if (i == 4) EXPECT_EQ(block, tone(i));
    }
}

TEST(EqState, CApiValidatesCountAndResets) {
    auto* handle = howl_engine_create();
    ASSERT_NE(handle, nullptr);
    const auto state = vShape();
    const auto count = static_cast<int32_t>(state.bandsDb.size());
    const auto ok = static_cast<int32_t>(howl::Status::Ok);
    const auto invalid = static_cast<int32_t>(howl::Status::InvalidArgument);
    const auto null = static_cast<int32_t>(howl::Status::NullHandle);
    EXPECT_EQ(howl_engine_apply_eq_state(handle, state.preampDb, state.bandsDb.data(), count), ok);
    EXPECT_EQ(howl_engine_apply_eq_state(handle, state.preampDb, state.bandsDb.data(), count - 1),
              invalid);
    EXPECT_EQ(howl_engine_apply_eq_state(handle, state.preampDb, nullptr, count), invalid);
    EXPECT_EQ(howl_engine_reset_eq_to_flat(handle), ok);
    EXPECT_EQ(howl_engine_reset_eq_to_flat(nullptr), null);
    howl_engine_destroy(handle);
}

TEST(EqState, ParametricResponseMatchesRenderedTonesAndRejectsInvalidUpdates) {
    for (int rate : {44100, 48000}) {
        for (auto type : {howl::ParametricFilterType::Peak,
                          howl::ParametricFilterType::LowShelf,
                          howl::ParametricFilterType::HighShelf}) {
            howl::ProcessGraph graph;
            graph.prepare(rate, kFrames, 2);
            howl::DspSettings settings{};
            settings.mode = howl::EqMode::Parametric;
            settings.bandsDb.fill(12);  // This preset belongs to the inactive Graphic mode.
            settings.parametricBandCount = 2;
            settings.parametricBands[0] = {type, 800, 10, 0.8};
            settings.parametricBands[1] = {howl::ParametricFilterType::Peak, 1200, -6, 1.2};
            ASSERT_TRUE(graph.applyDspSettings(settings));
            auto invalid = settings;
            invalid.parametricBands[0].q = 0;
            EXPECT_FALSE(graph.applyDspSettings(invalid));

            double rendered = 0;
            double input = 0;
            for (int block = 0; block < 150; ++block) {
                Block samples;
                for (int i = 0; i < kFrames; ++i) {
                    const float source = 0.02f * std::sin(2.0 * std::numbers::pi *
                        (block * kFrames + i) * 1000.0 / rate);
                    samples[i * 2] = samples[i * 2 + 1] = source;
                    if (block >= 50) input += source * source;
                }
                graph.process(samples.data(), kFrames, 2);
                if (block >= 50) {
                    for (int i = 0; i < kFrames; ++i) rendered += samples[i * 2] * samples[i * 2];
                }
            }
            const double expected = howl::makeParametricFilter(rate, settings.parametricBands[0]).magnitude(rate, 1000)
                * howl::makeParametricFilter(rate, settings.parametricBands[1]).magnitude(rate, 1000);
            EXPECT_NEAR(10 * std::log10(rendered / input), 20 * std::log10(expected), 0.01);
            graph.setBypassed(true);
            auto block = tone(0);
            graph.process(block.data(), kFrames, 2);
            EXPECT_EQ(block, tone(0));
        }
    }
    const howl::ParametricBand aboveNyquist{howl::ParametricFilterType::Peak, 22000, 12, 10};
    EXPECT_EQ(howl::makeParametricFilter(44000, aboveNyquist), howl::BiquadCoefficients{});
}

TEST(EqState, AutomaticHeadroomAccountsForCombinedBoostAndPreamp) {
    for (auto mode : {howl::EqMode::Graphic, howl::EqMode::Parametric}) {
        howl::ProcessGraph graph;
        for (int rate : {44100, 48000}) {
            graph.prepare(rate, kFrames, 2);
            howl::DspSettings settings{};
            settings.mode = mode;
            settings.autoHeadroom = true;
            settings.preampDb = 12;
            settings.bandsDb.fill(12);
            settings.parametricBandCount = 2;
            settings.parametricBands[0] = {howl::ParametricFilterType::Peak, 500, 12, 2};
            settings.parametricBands[1] = {howl::ParametricFilterType::Peak, 500, 12, 3};
            ASSERT_TRUE(graph.applyDspSettings(settings));
            const double eqPeakDb = howl::test::eqMagnitudePeakDb(settings, rate);
            howl::TruePeakLimiter meter;
            meter.prepare(rate, kFrames, 2);
            float truePeak = 0.0f;
            int above = 0;
            for (int block = 0; block < 120; ++block) {
                Block samples;
                for (int i = 0; i < kFrames; ++i) {
                    const float source = std::sin(2.0 * std::numbers::pi *
                        (block * kFrames + i) * 500.0 / rate);
                    samples[i * 2] = samples[i * 2 + 1] = source;
                }
                std::size_t allocations = 0;
                {
                    AllocationTracker tracker(allocations);
                    graph.process(samples.data(), kFrames, 2);
                }
                EXPECT_EQ(allocations, 0u);
                truePeak = std::max(truePeak, meter.scanTruePeak(samples.data(), kFrames));
                for (float sample : samples) {
                    if (std::abs(sample) > 1.0f) ++above;
                }
            }
            const double trim = graph.headroomAttenuationDb();
            std::cout << "EqState.AutomaticHeadroomAccountsForCombinedBoostAndPreamp mode="
                      << (mode == howl::EqMode::Graphic ? "graphic" : "parametric")
                      << " rate=" << rate << " trimDb=" << trim << " eqPeakDb=" << eqPeakDb
                      << " truePeak=" << truePeak << " aboveFullScale=" << above << '\n';
            EXPECT_NEAR(trim, std::max(0.0, eqPeakDb), 0.1) << rate;
            EXPECT_EQ(above, 0) << rate;
            EXPECT_LE(truePeak, 1.0f) << rate;
        }
    }
}

TEST(EqState, AutoHeadroomCapsMixedSignalPeaksDuringRapidEdits) {
    for (int rate : {44100, 48000}) {
        howl::ProcessGraph graph;
        graph.prepare(rate, kFrames, 2);
        howl::DspSettings settings{};
        settings.mode = howl::EqMode::Parametric;
        settings.autoHeadroom = true;
        settings.preampDb = 12;
        settings.parametricBandCount = 3;
        settings.parametricBands[0] = {howl::ParametricFilterType::LowShelf, 200, -6, 0.8};
        settings.parametricBands[1] = {howl::ParametricFilterType::Peak, 1300, -8, 2};
        settings.parametricBands[2] = {howl::ParametricFilterType::HighShelf, 1600, 10, 1};
        ASSERT_TRUE(graph.applyDspSettings(settings));
        howl::TruePeakLimiter meter;
        meter.prepare(rate, kFrames, 2);
        howl::test::LimitStats stats;
        float previous = 0.0f;
        bool havePrevious = false;
        float steadyDelta = 0.0f;
        float editDelta = 0.0f;
        for (int block = 0; block < 4200; ++block) {
            if (block >= 2100 && block % 2 == 0) {
                settings.parametricBands[2].gainDb = block % 4 == 0 ? 10 : -4;
                ASSERT_TRUE(graph.applyDspSettings(settings));
            }
            Block input{};
            for (int frame = 0; frame < kFrames; ++frame) {
                const int offset = block * kFrames + frame;
                const double t = 2 * std::numbers::pi * offset / rate;
                const float sample = offset % 997 == 0 ? 0.99f :
                    static_cast<float>(0.49 * (std::sin(500 * t) + std::sin(1300 * t)));
                input[2 * frame] = sample;
                input[2 * frame + 1] = -sample * 0.5f;
            }
            std::size_t allocations = 0;
            {
                AllocationTracker tracker(allocations);
                graph.process(input.data(), kFrames, 2);
            }
            ASSERT_EQ(allocations, 0u);
            howl::test::accumulateLimitStats(stats, meter, input.data(), kFrames, 2, graph.truePeakCeiling());
            for (int frame = 0; frame < kFrames; ++frame) {
                ASSERT_TRUE(std::isfinite(input[2 * frame]));
                ASSERT_FLOAT_EQ(input[2 * frame] * -0.5f, input[2 * frame + 1]);
                if (havePrevious) {
                    const float delta = std::abs(input[2 * frame] - previous);
                    if (block >= 200 && block < 2100) steadyDelta = std::max(steadyDelta, delta);
                    if (block >= 2100) editDelta = std::max(editDelta, delta);
                }
                previous = input[2 * frame];
                havePrevious = true;
            }
        }
        const double imd = howl::test::smpteImdPercent(settings, rate);
        const double deltaRatio = steadyDelta > 0.0f ? editDelta / steadyDelta : 0.0;
        std::cout << "EqState.AutoHeadroomCapsMixedSignalPeaksDuringRapidEdits rate=" << rate
                  << " samplePeak=" << stats.samplePeak << " truePeak=" << stats.truePeak
                  << " flatRun=" << stats.flatRun << " imdPercent=" << imd
                  << " deltaRatio=" << deltaRatio << '\n';
        EXPECT_EQ(stats.aboveFullScale, 0) << rate;
        EXPECT_EQ(stats.nonfinite, 0) << rate;
        EXPECT_LE(stats.truePeak, 1.0f) << rate;
        EXPECT_LT(stats.flatRun, 3) << rate;
        EXPECT_LT(imd, 1.0) << rate;
        EXPECT_GT(steadyDelta, 0.0f) << rate;
        EXPECT_LT(editDelta, 2.0f * steadyDelta) << rate;
    }
}
