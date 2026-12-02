#include "howl/dsp/process_graph.h"
#include "howl/dsp/graphic_eq.h"

#include "gain_node.h"

#include <algorithm>
#include <atomic>
#include <cmath>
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

float estimateAttenuation(double sampleRate, const DspSettings& state, const FilterBank& parametric) {
    FilterBank filters = parametric;
    if (state.mode == EqMode::Graphic) {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            filters[i] = GraphicEq::responseCoefficients(sampleRate, i, state.bandsDb[i]);
        }
    }
    auto magnitude = [&](double frequency) {
        double combined = 1.0;
        for (const auto& filter : filters) {
            if (filter != BiquadCoefficients{}) combined *= filter.magnitude(sampleRate, frequency);
        }
        return combined;
    };
    const auto nyquist = sampleRate * 0.5;
    double peak = std::max(magnitude(0.0), magnitude(nyquist));
    const auto low = std::min(1.0, nyquist);
    for (int i = 1; i < 1024; ++i) {
        peak = std::max(peak, magnitude(low * std::pow(nyquist / low, i / 1024.0)));
    }
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const auto center = state.mode == EqMode::Graphic
            ? GraphicEq::kBandCentersHz[i] : state.parametricBands[i].frequencyHz;
        if (center < nyquist) peak = std::max(peak, magnitude(center));
    }
    const double boost = state.preampDb + 20.0 * std::log10(peak);
    return boost > 0.0 ? static_cast<float>(boost + 0.1) : 0.0f;
}

struct ParametricStage {
    struct History {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    };
    FilterBank current{}, start{}, target{};
    std::array<int, kEqBandCount> remaining{};
    std::array<std::vector<History>, kEqBandCount> history;
    int ramp = 1;

    void prepare(double rate, int channels) {
        ramp = static_cast<int>(std::clamp(std::ceil(rate * 0.020), 1.0,
            static_cast<double>(std::numeric_limits<int>::max())));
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
                    const double y = c.b0 * x + c.b1 * state.x1 + c.b2 * state.x2
                        - c.a1 * state.y1 - c.a2 * state.y2;
                    state = {x, state.x1, y, state.y1};
                    *sample++ = static_cast<float>(y);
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
        if (!protectPeaks) return;
        constexpr float ceiling = 0.999f;
        for (int32_t frame = 0; frame < frames; ++frame, samples += channelCount) {
            float peak = 0.0f;
            for (int32_t channel = 0; channel < channelCount; ++channel) {
                peak = std::max(peak, std::abs(samples[channel]));
            }
            // Apply the same instantaneous reduction to every channel to preserve balance.
            const float limit = peak > ceiling ? ceiling / peak : 1.0f;
            peakGain = std::min(limit, peakGain + (1.0f - peakGain) * peakRelease);
            if (peakGain < 1.0f) {
                for (int32_t channel = 0; channel < channelCount; ++channel) {
                    samples[channel] *= peakGain;
                }
            }
        }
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
            next.attenuationDb = estimateAttenuation(sampleRate, target, next.filters);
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
    impl_->peakRelease = static_cast<float>(-std::expm1(-1.0 / (0.050 * sampleRate)));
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
    impl_->target.preampDb = std::clamp(gainDb, -24.0f, 12.0f);
    impl_->publish();
    return true;
}

bool ProcessGraph::setEqBandGainDb(int32_t band, float gainDb) noexcept {
    if (band < 0 || static_cast<std::size_t>(band) >= kEqBandCount || !std::isfinite(gainDb)) {
        return false;
    }
    std::lock_guard lock(impl_->targetMutex);
    impl_->target.bandsDb[band] = std::clamp(gainDb, -12.0f, 12.0f);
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
    impl_->target.preampDb = std::clamp(state.preampDb, -24.0f, 12.0f);
    std::transform(state.bandsDb.begin(), state.bandsDb.end(), impl_->target.bandsDb.begin(),
                   [](float gain) { return std::clamp(gain, -12.0f, 12.0f); });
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
