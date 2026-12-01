#include "howl/dsp/eq/headroom.h"

#include "howl/dsp/graphic_eq.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace howl {
namespace {

double cascadeMagnitude(
    const std::array<BiquadCoefficients, kEqBandCount>& filters,
    double sampleRate,
    double frequency) {
    double combined = 1.0;
    for (const auto& filter : filters) {
        if (filter != BiquadCoefficients{}) combined *= filter.magnitude(sampleRate, frequency);
    }
    return combined;
}

// Golden-section search of one bracket. The response of a short cascade is
// smooth between the coarse samples, so this lands on the true local peak.
double refinePeak(
    const std::array<BiquadCoefficients, kEqBandCount>& filters,
    double sampleRate,
    double left,
    double right) {
    constexpr double kInvPhi = 0.6180339887498948;
    double a = left;
    double b = right;
    double c = b - (b - a) * kInvPhi;
    double d = a + (b - a) * kInvPhi;
    double mc = cascadeMagnitude(filters, sampleRate, c);
    double md = cascadeMagnitude(filters, sampleRate, d);
    for (int i = 0; i < 40; ++i) {
        if (mc > md) {
            b = d;
            d = c;
            md = mc;
            c = b - (b - a) * kInvPhi;
            mc = cascadeMagnitude(filters, sampleRate, c);
        } else {
            a = c;
            c = d;
            mc = md;
            d = a + (b - a) * kInvPhi;
            md = cascadeMagnitude(filters, sampleRate, d);
        }
    }
    return std::max(mc, md);
}

double magnitudePeakGain(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& filters) {
    const double nyquist = sampleRate * 0.5;
    if (!(nyquist > 0.0) || !std::isfinite(nyquist)) return 1.0;
    constexpr int kGrid = 2048;
    const double dc = cascadeMagnitude(filters, sampleRate, 0.0);
    const double top = cascadeMagnitude(filters, sampleRate, nyquist);
    double best = std::max(dc, top);
    double bestHz = top >= dc ? nyquist : 0.0;
    double previous = dc;
    for (int i = 1; i <= kGrid; ++i) {
        const double hz = nyquist * static_cast<double>(i) / kGrid;
        const double level = cascadeMagnitude(filters, sampleRate, hz);
        if (level >= previous && level >= best) {
            best = level;
            bestHz = hz;
        }
        previous = level;
    }
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const double center = state.mode == EqMode::Graphic
            ? GraphicEq::kBandCentersHz[i] : state.parametricBands[i].frequencyHz;
        if (!(center > 0.0) || center >= nyquist) continue;
        const double level = cascadeMagnitude(filters, sampleRate, center);
        if (level > best) {
            best = level;
            bestHz = center;
        }
    }
    const double bracket = std::max(nyquist / kGrid, 1.0);
    const double left = std::max(0.0, bestHz - bracket);
    const double right = std::min(nyquist, bestHz + bracket);
    if (right > left) best = std::max(best, refinePeak(filters, sampleRate, left, right));
    return std::max(best, 1.0e-12);
}

}  // namespace

float estimateHeadroomAttenuationDb(
    double sampleRate,
    const DspSettings& state,
    const std::array<BiquadCoefficients, kEqBandCount>& parametric) {
    auto filters = parametric;
    if (state.mode == EqMode::Graphic) {
        for (std::size_t i = 0; i < filters.size(); ++i) {
            filters[i] = GraphicEq::responseCoefficients(sampleRate, i, state.bandsDb[i]);
        }
    }
    // The preamp stays outside this peak. Folding it in would cancel every
    // preamp move, and the impulse-response sum over-reads cuts and bass.
    const double peakDb = 20.0 * std::log10(magnitudePeakGain(sampleRate, state, filters));
    if (!std::isfinite(peakDb) || peakDb <= 0.0) return 0.0f;
    return static_cast<float>(peakDb + EqParams::kHeadroomMarginDb);
}

float truePeakCeilingLinear() noexcept {
    return static_cast<float>(std::pow(10.0, EqParams::kTruePeakCeilingDb / 20.0));
}

namespace {

float sinc(float x) noexcept {
    if (std::abs(x) < 1.0e-6f) return 1.0f;
    const float pix = static_cast<float>(std::numbers::pi) * x;
    return std::sin(pix) / pix;
}

}  // namespace

float besselI0(float x) noexcept {
    float sum = 1.0f;
    float term = 1.0f;
    const float half = 0.5f * x;
    for (int k = 1; k < 24; ++k) {
        term *= half / static_cast<float>(k);
        term *= half / static_cast<float>(k);
        sum += term;
    }
    return sum;
}

void TruePeakLimiter::designKernel() noexcept {
    const float beta = 8.0f;
    const float i0Beta = besselI0(beta);
    const float center = 0.5f * static_cast<float>(kTaps - 1);
    for (int phase = 0; phase < kPhases; ++phase) {
        const float frac = static_cast<float>(phase + 1) / static_cast<float>(kPhases + 1);
        float sum = 0.0f;
        for (int tap = 0; tap < kTaps; ++tap) {
            const float r = 2.0f * static_cast<float>(tap) / static_cast<float>(kTaps - 1) - 1.0f;
            const float window = besselI0(beta * std::sqrt(std::max(0.0f, 1.0f - r * r))) / i0Beta;
            const float x = static_cast<float>(tap) - center - frac;
            kernel_[phase][tap] = sinc(x) * window;
            sum += kernel_[phase][tap];
        }
        if (sum != 0.0f) {
            for (int tap = 0; tap < kTaps; ++tap) kernel_[phase][tap] /= sum;
        }
    }
    // A short kernel's passband can sit a hair over unity. Scale it so a
    // full-scale sine is not reported as a true-peak over.
    float peakGain = 1.0f;
    if (sampleRate_ > 0.0) {
        for (int step = 1; step <= 48; ++step) {
            const double frequency = sampleRate_ * 0.45 * static_cast<double>(step) / 48.0;
            const double omega = 2.0 * std::numbers::pi * frequency / sampleRate_;
            for (int phaseShift = 0; phaseShift < 8; ++phaseShift) {
                const double offset = 0.4 * static_cast<double>(phaseShift);
                float framePeak = 0.0f;
                const int origin = 64;
                for (int phase = 0; phase < kPhases; ++phase) {
                    float sum = 0.0f;
                    for (int tap = 0; tap < kTaps; ++tap) {
                        const double n = static_cast<double>(origin + tap - (kTaps / 2 - 1));
                        sum += kernel_[phase][tap] *
                               static_cast<float>(std::sin(omega * n + offset));
                    }
                    framePeak = std::max(framePeak, std::abs(sum));
                }
                const float sample = static_cast<float>(std::abs(std::sin(omega * origin + offset)));
                peakGain = std::max(peakGain, std::max(framePeak, sample));
            }
        }
    }
    if (peakGain > 1.0f) {
        const float scale = 1.0f / peakGain;
        for (int phase = 0; phase < kPhases; ++phase) {
            for (int tap = 0; tap < kTaps; ++tap) kernel_[phase][tap] *= scale;
        }
    }
}

void TruePeakLimiter::prepare(double sampleRate, int32_t maxBlock, int32_t channels) {
    prepared_ = false;
    lookahead_ = 0;
    gain_ = 1.0f;
    history_.clear();
    truePeak_.clear();
    allowed_.clear();
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || maxBlock <= 0 || channels <= 0) return;
    const int maxLook = std::max(1, static_cast<int>(std::floor(sampleRate * 0.005)));
    int look = static_cast<int>(std::lround(sampleRate * EqParams::kLimiterLookaheadSeconds));
    if (look < 1) look = 1;
    if (look > maxLook) look = maxLook;
    if (look > maxBlock) look = maxBlock;
    sampleRate_ = sampleRate;
    lookahead_ = look;
    channels_ = channels;
    maxBlock_ = maxBlock;
    ceiling_ = truePeakCeilingLinear();
    const double attackSamples = std::max(1.0, EqParams::kLimiterAttackSeconds * sampleRate);
    const double releaseSamples = std::max(1.0, EqParams::kLimiterReleaseSeconds * sampleRate);
    // Full-range steps, so a reduction of any depth returns to exactly 1
    // inside one release time and falls inside one attack time.
    attackStep_ = static_cast<float>(1.0 / attackSamples);
    releaseStep_ = static_cast<float>(1.0 / releaseSamples);
    holdSamples_ = std::max(1, static_cast<int>(std::lround(EqParams::kLimiterHoldSeconds * sampleRate)));
    designKernel();
    history_.assign(static_cast<std::size_t>(channels) * kTaps, 0.0f);
    truePeak_.assign(static_cast<std::size_t>(maxBlock), 0.0f);
    allowed_.assign(static_cast<std::size_t>(maxBlock), 1.0f);
    window_.assign(static_cast<std::size_t>(maxBlock) + 1u, 0);
    prepared_ = true;
    reset();
}

void TruePeakLimiter::reset() noexcept {
    gain_ = 1.0f;
    holdLeft_ = 0;
    std::fill(history_.begin(), history_.end(), 0.0f);
}

float TruePeakLimiter::sampleAt(
    const float* interleaved, int32_t frames, int32_t channel, int32_t index) const noexcept {
    if (channel < 0 || channel >= channels_) return 0.0f;
    // Holding the last sample beats padding with silence: a zero pad is a
    // step, and the kernel reports that step as a true-peak over.
    if (index >= frames) {
        if (frames <= 0) return 0.0f;
        const float sample = interleaved[static_cast<std::size_t>((frames - 1) * channels_ + channel)];
        return std::isfinite(sample) ? sample : 0.0f;
    }
    if (index >= 0) {
        const float sample = interleaved[static_cast<std::size_t>(index * channels_ + channel)];
        return std::isfinite(sample) ? sample : 0.0f;
    }
    const int slot = kTaps + index;
    if (slot < 0) return 0.0f;
    const float sample = history_[static_cast<std::size_t>(channel * kTaps + slot)];
    return std::isfinite(sample) ? sample : 0.0f;
}

void TruePeakLimiter::captureHistory(const float* interleaved, int32_t frames) noexcept {
    for (int32_t channel = 0; channel < channels_; ++channel) {
        for (int tap = 0; tap < kTaps; ++tap) {
            const int32_t index = frames - kTaps + tap;
            history_[static_cast<std::size_t>(channel * kTaps + tap)] =
                sampleAt(interleaved, frames, channel, index);
        }
    }
}

float TruePeakLimiter::scan(const float* interleaved, int32_t frames) noexcept {
    float blockPeak = 0.0f;
    for (int32_t frame = 0; frame < frames; ++frame) {
        float framePeak = 0.0f;
        for (int32_t channel = 0; channel < channels_; ++channel) {
            framePeak = std::max(framePeak, std::abs(sampleAt(interleaved, frames, channel, frame)));
            for (int phase = 0; phase < kPhases; ++phase) {
                float sum = 0.0f;
                for (int tap = 0; tap < kTaps; ++tap) {
                    sum += kernel_[phase][tap] *
                           sampleAt(interleaved, frames, channel, frame + tap - (kTaps / 2 - 1));
                }
                framePeak = std::max(framePeak, std::abs(sum));
            }
        }
        if (!std::isfinite(framePeak)) framePeak = 0.0f;
        truePeak_[static_cast<std::size_t>(frame)] = framePeak;
        blockPeak = std::max(blockPeak, framePeak);
    }
    return blockPeak;
}

float TruePeakLimiter::scanTruePeak(const float* interleaved, int32_t frames) noexcept {
    if (!prepared_ || interleaved == nullptr || frames <= 0 || frames > maxBlock_) return 0.0f;
    const float peak = scan(interleaved, frames);
    captureHistory(interleaved, frames);
    return peak;
}

float interleavedTruePeak4x(const float* interleaved, int32_t frames, int32_t channels) {
    if (interleaved == nullptr || frames <= 0 || channels <= 0) return 0.0f;
    TruePeakLimiter detector;
    detector.prepare(48000.0, frames, channels);
    return detector.scanTruePeak(interleaved, frames);
}

void TruePeakLimiter::process(
    float* interleaved, int32_t frames, int32_t channels, bool enabled) noexcept {
    if (!enabled) {
        if (gain_ != 1.0f) reset();
        return;
    }
    if (!prepared_ || interleaved == nullptr || frames <= 0 || channels != channels_ ||
        frames > maxBlock_) {
        return;
    }
    const float blockPeak = scan(interleaved, frames);
    // 0 dBFS true peak is the threshold. A full-scale sine sits on it and
    // must pass through unchanged. Above it, the gain target is -0.1 dBTP.
    constexpr float kFullScale = 1.0f;
    if (blockPeak <= kFullScale && gain_ == 1.0f) {
        holdLeft_ = 0;
        captureHistory(interleaved, frames);
        return;
    }
    const int32_t look = std::max(lookahead_, 1);
    // Sliding-window maximum of the true peak over the lookahead. The ring
    // is sized in prepare(); nothing here allocates.
    const int cap = static_cast<int>(window_.size());
    int head = 0;
    int tail = 0;
    auto popFront = [&](int oldest) {
        while (head != tail && window_[static_cast<std::size_t>(head)] < oldest) {
            head = (head + 1) % cap;
        }
    };
    auto push = [&](int index) {
        const float level = truePeak_[static_cast<std::size_t>(index)];
        while (head != tail) {
            const int previous = (tail - 1 + cap) % cap;
            if (truePeak_[static_cast<std::size_t>(window_[static_cast<std::size_t>(previous)])] > level) {
                break;
            }
            tail = previous;
        }
        window_[static_cast<std::size_t>(tail)] = index;
        tail = (tail + 1) % cap;
    };
    for (int32_t frame = 0; frame < frames; ++frame) {
        popFront(frame);
        const int32_t ahead = std::min(frames - 1, frame + look - 1);
        while (tail == head || window_[static_cast<std::size_t>((tail - 1 + cap) % cap)] < ahead) {
            const int next = tail == head ? frame : window_[static_cast<std::size_t>((tail - 1 + cap) % cap)] + 1;
            if (next > ahead) break;
            push(next);
        }
        const float peak = truePeak_[static_cast<std::size_t>(window_[static_cast<std::size_t>(head)])];
        allowed_[static_cast<std::size_t>(frame)] =
            (std::isfinite(peak) && peak > kFullScale) ? ceiling_ / peak : 1.0f;
    }
    // Hold the deepest reduction across a low-frequency cycle, then release.
    // Without the hold the gain lifts between 60 Hz crests and snaps back.
    float floor = gain_;
    for (int32_t frame = 0; frame < frames; ++frame) {
        const float target = allowed_[static_cast<std::size_t>(frame)];
        // An equal crest refreshes the hold. A higher target (quieter
        // signal) does not, so a decaying ring still releases.
        if (target < floor) {
            floor = target;
            holdLeft_ = holdSamples_;
        } else if (target == floor) {
            holdLeft_ = holdSamples_;
        } else if (holdLeft_ > 0) {
            --holdLeft_;
        } else if (floor < target) {
            floor += releaseStep_;
            if (floor > target) floor = target;
            if (floor >= 1.0f) {
                floor = 1.0f;
                holdLeft_ = 0;
            }
        }
        allowed_[static_cast<std::size_t>(frame)] = floor;
    }
    // The window drops in a step. Spread that drop backward over the attack
    // so the gain arrives at the target instead of jumping.
    for (int32_t frame = frames - 2; frame >= 0; --frame) {
        const float risen = allowed_[static_cast<std::size_t>(frame + 1)] + attackStep_;
        if (risen < allowed_[static_cast<std::size_t>(frame)]) {
            allowed_[static_cast<std::size_t>(frame)] = risen > 1.0f ? 1.0f : risen;
        }
    }
    float gain = gain_;
    bool reduce = false;
    for (int32_t frame = 0; frame < frames; ++frame) {
        const float capGain = allowed_[static_cast<std::size_t>(frame)];
        // Hold and release are already in the envelope. Copy it.
        gain = capGain;
        if (gain >= 1.0f) gain = 1.0f;
        if (!(gain > 0.0f) || !std::isfinite(gain)) gain = 1.0f;
        allowed_[static_cast<std::size_t>(frame)] = gain;
        if (gain < 1.0f) reduce = true;
    }
    gain_ = gain;
    captureHistory(interleaved, frames);
    if (!reduce) return;
    float* sample = interleaved;
    for (int32_t frame = 0; frame < frames; ++frame) {
        const float frameGain = allowed_[static_cast<std::size_t>(frame)];
        if (frameGain == 1.0f) {
            sample += channels;
            continue;
        }
        for (int32_t channel = 0; channel < channels; ++channel) {
            *sample++ *= frameGain;
        }
    }
}

}  // namespace howl
