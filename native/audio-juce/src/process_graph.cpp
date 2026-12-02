#include "howl/dsp/process_graph.h"
#include "howl/dsp/graphic_eq.h"

#include "gain_node.h"
#include "howl/dsp/eq/direct_form.h"
#include "howl/dsp/eq/headroom.h"
#include "howl/dsp/eq/smoothing.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>

namespace howl {
namespace {

constexpr unsigned kPending = 1u << 2;
constexpr unsigned kSlotMask = kPending - 1;
static_assert(std::atomic<unsigned>::is_always_lock_free);
static_assert(std::atomic<float>::is_always_lock_free);

using FilterBank = std::array<BiquadCoefficients, kEqBandCount>;

struct PreparedEq {
    DspSettings settings;
    FilterBank filters;
    float attenuationDb = 0;
};

struct ParametricStage {
    struct History {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
    FilterBank current{}, start{}, target{};
    std::array<int, kEqBandCount> remaining{};
    std::array<std::vector<History>, kEqBandCount> history;
    int ramp = 1;

    void prepare(double rate, int channels) {
        ramp = eqRampFrames(rate);
        for (auto& band : history) band.resize(channels);
        reset();
    }

    void reset() noexcept {
        current = target;
        remaining.fill(0);
        for (auto& band : history) std::fill(band.begin(), band.end(), History{});
    }

    void setTarget(const FilterBank& filters) noexcept {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            if (filters[i] != target[i]) {
                start[i] = current[i];
                target[i] = filters[i];
                remaining[i] = ramp;
            }
        }
    }

    void process(float* samples, int frames) noexcept {
        for (std::size_t i = 0; i < history.size(); ++i) {
            if (remaining[i] == 0 && current[i] == BiquadCoefficients{}) continue;
            auto* sample = samples;
            for (int frame = 0; frame < frames; ++frame) {
                if (remaining[i] > 0) {
                    const double t = 1.0 - static_cast<double>(--remaining[i]) / ramp;
                    const auto [b0, b1, b2, a1, a2] = start[i].values();
                    const auto& end = target[i];
                    // QA-FINDING: linear coefficient ramps stay inside the stability
                    // triangle. They can still overshoot the endpoint gain.
                    // One shelf-to-shelf morph reached 13.1 dB between +12 and -12.
                    current[i] = {std::lerp(b0, end.b0, t), std::lerp(b1, end.b1, t),
                                  std::lerp(b2, end.b2, t), std::lerp(a1, end.a1, t),
                                  std::lerp(a2, end.a2, t)};
                }
                const auto& c = current[i];
                if (c == BiquadCoefficients{}) {
                    // Discard the old filter history once its output is dry.
                    std::fill(history[i].begin(), history[i].end(), History{});
                    break;
                }
                for (auto& state : history[i]) {
                    const double x = *sample;
                    // QA-OPT: float store between series bands. Same note as the graphic loop.
                    *sample++ = static_cast<float>(processDirectForm1(state, x, c));
                }
            }
        }
    }
};

}  // namespace

struct ProcessGraph::Impl {
    bool prepared = false;
    bool bypassed = false;
    double sampleRate = 0.0;
    int32_t maxBlockSize = 0;
    int32_t channelCount = 0;

    GainNode gain;
    GraphicEq eq;
    ParametricStage parametric;
    std::atomic<float> attenuationDb{0};
    bool protectPeaks = false;
    float peakGain = 1.0f;
    float peakRelease = 0.0f;

    void protectSamplePeaks(float* samples, int32_t frames) noexcept {
        applySamplePeakGuard(samples, frames, channelCount, protectPeaks, peakGain, peakRelease);
    }

    std::mutex targetMutex;  // Serializes control writers only.
    DspSettings target{};
    std::array<PreparedEq, 3> slots{};
    unsigned writeSlot = 0;
    unsigned readSlot = 1;
    std::atomic<unsigned> exchangeSlot{2};

    void publish() noexcept {
        // Each side owns its slot until handing it off through exchangeSlot.
        PreparedEq next{};
        next.settings = target;
        if (sampleRate > 0 && target.mode == EqMode::Parametric) {
            for (unsigned i = 0; i < target.parametricBandCount; ++i) {
                next.filters[i] = makeParametricFilter(sampleRate, target.parametricBands[i]);
            }
        }
        if (sampleRate > 0 && target.autoHeadroom) {
            next.attenuationDb = estimateHeadroomAttenuationDb(sampleRate, target, next.filters);
        }
        slots[writeSlot] = next;
        writeSlot = exchangeSlot.exchange(writeSlot | kPending, std::memory_order_acq_rel)
                    & kSlotMask;
    }

    void consume() noexcept {
        if ((exchangeSlot.load(std::memory_order_acquire) & kPending) == 0) {
            return;
        }
        readSlot = exchangeSlot.exchange(readSlot, std::memory_order_acq_rel) & kSlotMask;
        const auto& state = slots[readSlot];
        gain.setTargetGainDb(state.settings.preampDb - state.attenuationDb);
        eq.setBandGainsDb(state.settings.mode == EqMode::Graphic
            ? state.settings.bandsDb : std::array<float, kEqBandCount>{});
        parametric.setTarget(state.filters);
        if (protectPeaks != state.settings.autoHeadroom) peakGain = 1.0f;
        protectPeaks = state.settings.autoHeadroom;
        attenuationDb.store(state.attenuationDb, std::memory_order_relaxed);
    }
};

ProcessGraph::ProcessGraph() : impl_(new Impl) {}

ProcessGraph::~ProcessGraph() {
    delete impl_;
    impl_ = nullptr;
}

void ProcessGraph::prepare(double sampleRate, int32_t maxBlockSize, int32_t channelCount) {
    if (impl_ == nullptr) {
        return;
    }
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || maxBlockSize <= 0 || channelCount <= 0) {
        impl_->prepared = false;
        return;
    }

    {
        std::lock_guard lock(impl_->targetMutex);
        impl_->sampleRate = sampleRate;
        impl_->publish();
    }
    impl_->maxBlockSize = maxBlockSize;
    impl_->channelCount = channelCount;
    impl_->peakRelease = static_cast<float>(
        -std::expm1(-1.0 / (EqParams::kLimiterReleaseSeconds * sampleRate)));
    impl_->peakGain = 1.0f;

    impl_->consume();
    impl_->gain.prepare(sampleRate);
    impl_->eq.prepare(sampleRate, channelCount);
    impl_->parametric.prepare(sampleRate, channelCount);

    impl_->prepared = true;
}

void ProcessGraph::reset() {
    if (impl_ == nullptr) {
        return;
    }
    impl_->consume();
    impl_->gain.reset();
    impl_->eq.reset();
    impl_->parametric.reset();
    impl_->peakGain = 1.0f;
}

bool ProcessGraph::setTargetGainDb(float gainDb) noexcept {
    if (!std::isfinite(gainDb)) {
        return false;
    }
    std::lock_guard lock(impl_->targetMutex);
    impl_->target.preampDb = std::clamp(gainDb, EqParams::kPreampMinDb, EqParams::kPreampMaxDb);
    impl_->publish();
    return true;
}

bool ProcessGraph::setEqBandGainDb(int32_t band, float gainDb) noexcept {
    if (band < 0 || static_cast<std::size_t>(band) >= kEqBandCount || !std::isfinite(gainDb)) {
        return false;
    }
    std::lock_guard lock(impl_->targetMutex);
    impl_->target.bandsDb[band] = std::clamp(gainDb, EqParams::kBandMinDb, EqParams::kBandMaxDb);
    impl_->publish();
    return true;
}

bool ProcessGraph::applyEqState(const EqState& state) noexcept {
    return applyDspSettings(DspSettings{state});
}

bool ProcessGraph::applyDspSettings(const DspSettings& state) noexcept {
    if (!std::isfinite(state.preampDb) || !std::all_of(
            state.bandsDb.begin(), state.bandsDb.end(), [](float gain) { return std::isfinite(gain); })) {
        return false;
    }
    if ((state.mode != EqMode::Graphic && state.mode != EqMode::Parametric) ||
        state.parametricBandCount > state.parametricBands.size() ||
        !std::all_of(state.parametricBands.begin(),
                     state.parametricBands.begin() + state.parametricBandCount,
                     isValidParametricBand)) {
        return false;
    }
    std::lock_guard lock(impl_->targetMutex);
    impl_->target = state;
    impl_->target.preampDb = std::clamp(state.preampDb, EqParams::kPreampMinDb, EqParams::kPreampMaxDb);
    std::transform(state.bandsDb.begin(), state.bandsDb.end(), impl_->target.bandsDb.begin(),
                   [](float gain) { return std::clamp(gain, EqParams::kBandMinDb, EqParams::kBandMaxDb); });
    impl_->publish();
    return true;
}

void ProcessGraph::resetEqToFlat() noexcept {
    std::lock_guard lock(impl_->targetMutex);
    impl_->target = {};
    impl_->publish();
}

void ProcessGraph::setBypassed(bool bypassed) {
    if (impl_ != nullptr) {
        impl_->bypassed = bypassed;
    }
}

bool ProcessGraph::isBypassed() const {
    return impl_ != nullptr && impl_->bypassed;
}

bool ProcessGraph::isPrepared() const {
    return impl_ != nullptr && impl_->prepared;
}

float ProcessGraph::headroomAttenuationDb() const noexcept {
    return impl_->bypassed ? 0.0f : impl_->attenuationDb.load(std::memory_order_relaxed);
}

double ProcessGraph::sampleRate() const {
    return impl_ != nullptr ? impl_->sampleRate : 0.0;
}

int32_t ProcessGraph::maxBlockSize() const {
    return impl_ != nullptr ? impl_->maxBlockSize : 0;
}

int32_t ProcessGraph::channelCount() const {
    return impl_ != nullptr ? impl_->channelCount : 0;
}

void ProcessGraph::process(float* interleaved, int32_t frames) {
    // REALTIME: no alloc / lock / I/O.
    if (impl_ == nullptr || interleaved == nullptr || frames <= 0) {
        return;
    }
    if (!impl_->prepared || impl_->bypassed) {
        return;
    }

    impl_->consume();
    // Order is the signal flow. Do not reorder it without remeasuring headroom.
    // QA-OPT: no denormal flush at this boundary. See the per-band note in graphic_eq.cpp.
    impl_->gain.process(interleaved, frames, impl_->channelCount);
    impl_->eq.process(interleaved, frames);
    impl_->parametric.process(interleaved, frames);
    impl_->protectSamplePeaks(interleaved, frames);
}

const char* ProcessGraph::backendName() {
#if HOWL_WITH_JUCE
    return "juce_dsp";
#else
    return "native";
#endif
}

}  // namespace howl
