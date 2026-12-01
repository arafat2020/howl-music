#include "howl/dsp/process_graph.h"
#include "howl/dsp/graphic_eq.h"

#include "gain_node.h"
#include "howl/dsp/eq/denormal.h"
#include "howl/dsp/eq/direct_form.h"
#include "howl/dsp/eq/headroom.h"
#include "howl/dsp/eq/smoothing.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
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
    FilterBank current{}, from{}, target{};
    std::array<int, kEqBandCount> remaining{};
    std::array<std::vector<History>, kEqBandCount> history;
    std::array<std::vector<History>, kEqBandCount> fromHistory;
    int ramp = 1;

    void prepare(double rate, int channels) {
        ramp = eqRampFrames(rate);
        for (auto& band : history) band.resize(static_cast<std::size_t>(channels));
        for (auto& band : fromHistory) band.resize(static_cast<std::size_t>(channels));
        reset();
    }

    void reset() noexcept {
        current = target;
        from = target;
        remaining.fill(0);
        for (auto& band : history) std::fill(band.begin(), band.end(), History{});
        for (auto& band : fromHistory) std::fill(band.begin(), band.end(), History{});
    }

    void setTarget(const FilterBank& filters) noexcept {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            if (filters[i] == target[i]) continue;
            if (history[i].size() != fromHistory[i].size()) continue;
            // `history` always belongs to `target`. Crossfade that finished
            // filter into the new one. Linear coefficient blends overshoot.
            from[i] = target[i];
            std::copy(history[i].begin(), history[i].end(), fromHistory[i].begin());
            target[i] = filters[i];
            std::copy(fromHistory[i].begin(), fromHistory[i].end(), history[i].begin());
            remaining[i] = ramp;
        }
    }

    void process(double* samples, int frames, int channels) noexcept {
        if (samples == nullptr || frames <= 0 || channels <= 0) return;
        if (history[0].size() != static_cast<std::size_t>(channels) ||
            fromHistory[0].size() != static_cast<std::size_t>(channels)) {
            return;
        }
        for (std::size_t i = 0; i < history.size(); ++i) {
            if (remaining[i] == 0 && current[i] == BiquadCoefficients{}) continue;
            double* sample = samples;
            for (int frame = 0; frame < frames; ++frame) {
                if (remaining[i] > 0) {
                    const double t = 1.0 - static_cast<double>(--remaining[i]) / static_cast<double>(ramp);
                    for (int channel = 0; channel < channels; ++channel) {
                        const double x = *sample;
                        const double outgoing = processDirectForm1(fromHistory[i][static_cast<std::size_t>(channel)], x, from[i]);
                        const double incoming = processDirectForm1(history[i][static_cast<std::size_t>(channel)], x, target[i]);
                        *sample++ = (1.0 - t) * outgoing + t * incoming;
                    }
                    if (remaining[i] == 0) current[i] = target[i];
                    continue;
                }
                const auto& c = current[i];
                if (c == BiquadCoefficients{}) {
                    std::fill(history[i].begin(), history[i].end(), History{});
                    std::fill(fromHistory[i].begin(), fromHistory[i].end(), History{});
                    break;
                }
                for (int channel = 0; channel < channels; ++channel) {
                    const double x = *sample;
                    *sample++ = processDirectForm1(history[i][static_cast<std::size_t>(channel)], x, c);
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
    float heldAttenuation = 0.0f;
    float activePreamp = 0.0f;
    int attenuationHold = 0;
    int rampFrames = 1;
    bool protectPeaks = false;
    float peakGain = 1.0f;
    float peakRelease = 0.0f;
    float minimumLimiterGain = 1.0f;
    std::uint64_t limiterSamples = 0;
    std::uint64_t limiterSamplesUnder1Db = 0;
    std::vector<double> workspace;

    void protectSamplePeaks(float* samples, int32_t frames) noexcept {
        applySamplePeakGuard(
            samples, frames, channelCount, protectPeaks, peakGain, peakRelease,
            minimumLimiterGain, limiterSamples, limiterSamplesUnder1Db);
    }

    void processBlock(float* interleaved, int32_t frames) noexcept {
        const std::size_t count = static_cast<std::size_t>(frames) * static_cast<std::size_t>(channelCount);
        if (interleaved == nullptr || frames <= 0 || count > workspace.size()) return;
        for (std::size_t i = 0; i < count; ++i) workspace[i] = interleaved[i];
        gain.process(workspace.data(), frames, channelCount);
        eq.process(workspace.data(), frames, channelCount);
        parametric.process(workspace.data(), frames, channelCount);
        for (std::size_t i = 0; i < count; ++i) interleaved[i] = static_cast<float>(workspace[i]);
        protectSamplePeaks(interleaved, frames);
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
        activePreamp = state.settings.preampDb;
        const float requested = state.attenuationDb;
        const float previousHeld = heldAttenuation;
        // A downward edit publishes a smaller trim while the previous, louder
        // filter is still crossfading out. Hold the larger trim for one ramp.
        if (requested >= heldAttenuation) {
            heldAttenuation = requested;
            attenuationHold = 0;
        } else {
            // Restart so the hold covers the latest crossfade, not an older one.
            attenuationHold = std::max(rampFrames, 1);
        }
        // An increase in trim is applied before this block, so the boost
        // cannot fade in ahead of the cut.
        gain.setTargetGainDb(activePreamp - heldAttenuation, heldAttenuation > previousHeld);
        eq.setBandGainsDb(state.settings.mode == EqMode::Graphic
            ? state.settings.bandsDb : std::array<float, kEqBandCount>{});
        parametric.setTarget(state.filters);
        if (protectPeaks != state.settings.autoHeadroom) peakGain = 1.0f;
        protectPeaks = state.settings.autoHeadroom;
        attenuationDb.store(requested, std::memory_order_relaxed);
    }

    void advanceAttenuationHold(int frames) noexcept {
        if (attenuationHold <= 0) return;
        attenuationHold -= frames;
        if (attenuationHold > 0) return;
        attenuationHold = 0;
        heldAttenuation = attenuationDb.load(std::memory_order_relaxed);
        gain.setTargetGainDb(activePreamp - heldAttenuation);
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
    if (channelCount > 0 && maxBlockSize > std::numeric_limits<int32_t>::max() / channelCount) {
        impl_->prepared = false;
        return;
    }
    impl_->maxBlockSize = maxBlockSize;
    impl_->channelCount = channelCount;
    impl_->workspace.assign(static_cast<std::size_t>(maxBlockSize) * static_cast<std::size_t>(channelCount), 0.0);
    impl_->peakRelease = static_cast<float>(
        -std::expm1(-1.0 / (EqParams::kLimiterReleaseSeconds * sampleRate)));
    impl_->peakGain = 1.0f;

    impl_->rampFrames = eqRampFrames(sampleRate);
    impl_->consume();
    impl_->attenuationHold = 0;
    impl_->heldAttenuation = impl_->attenuationDb.load(std::memory_order_relaxed);
    impl_->gain.setTargetGainDb(impl_->activePreamp - impl_->heldAttenuation);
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
    impl_->attenuationHold = 0;
    impl_->heldAttenuation = impl_->attenuationDb.load(std::memory_order_relaxed);
    impl_->gain.setTargetGainDb(impl_->activePreamp - impl_->heldAttenuation);
    impl_->gain.reset();
    impl_->eq.reset();
    impl_->parametric.reset();
    impl_->peakGain = 1.0f;
}

bool ProcessGraph::setTargetGainDb(float gainDb, bool enableAutoHeadroom) noexcept {
    if (!std::isfinite(gainDb)) {
        return false;
    }
    std::lock_guard lock(impl_->targetMutex);
    impl_->target.preampDb = std::clamp(gainDb, EqParams::kPreampMinDb, EqParams::kPreampMaxDb);
    if (enableAutoHeadroom) impl_->target.autoHeadroom = true;
    impl_->publish();
    return true;
}

bool ProcessGraph::setEqBandGainDb(int32_t band, float gainDb, bool enableAutoHeadroom) noexcept {
    if (band < 0 || static_cast<std::size_t>(band) >= kEqBandCount || !std::isfinite(gainDb)) {
        return false;
    }
    std::lock_guard lock(impl_->targetMutex);
    impl_->target.bandsDb[static_cast<std::size_t>(band)] =
        std::clamp(gainDb, EqParams::kBandMinDb, EqParams::kBandMaxDb);
    if (enableAutoHeadroom) impl_->target.autoHeadroom = true;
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

void ProcessGraph::resetLimiterObservation() noexcept {
    if (impl_ == nullptr) return;
    impl_->minimumLimiterGain = 1.0f;
    impl_->limiterSamples = 0;
    impl_->limiterSamplesUnder1Db = 0;
}

ProcessGraph::LimiterObservation ProcessGraph::limiterObservation() const noexcept {
    if (impl_ == nullptr) return {};
    return {impl_->minimumLimiterGain, impl_->limiterSamples, impl_->limiterSamplesUnder1Db};
}

void ProcessGraph::process(float* interleaved, int32_t frames) {
    process(interleaved, frames, -1);
}

void ProcessGraph::process(float* interleaved, int32_t frames, int32_t channelCount) {
    // REALTIME: no alloc / lock / I/O.
    if (impl_ == nullptr || interleaved == nullptr || frames <= 0) {
        return;
    }
    if (!impl_->prepared || impl_->bypassed) {
        return;
    }
    if (channelCount == -1) {
        channelCount = impl_->channelCount;
    } else if (channelCount != impl_->channelCount) {
        // The buffer's channel count is not the one prepare() built state for.
        // Leave the buffer alone instead of walking L/R through one filter.
        return;
    }
    if (channelCount <= 0 || impl_->maxBlockSize <= 0) return;
    // A callback larger than the prepared block is split so the double
    // workspace stays fixed. Absurd lengths are refused.
    if (frames > impl_->maxBlockSize && frames / impl_->maxBlockSize > 32) return;

    const ScopedNoDenormals denormals;
    impl_->consume();
    int32_t done = 0;
    while (done < frames) {
        const int32_t count = std::min(frames - done, impl_->maxBlockSize);
        impl_->processBlock(interleaved + static_cast<std::ptrdiff_t>(done) * channelCount, count);
        done += count;
    }
    impl_->advanceAttenuationHold(done);
}

const char* ProcessGraph::backendName() {
#if HOWL_WITH_JUCE
    return "juce_dsp";
#else
    return "native";
#endif
}

}  // namespace howl
