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
    // Only a limiter that was already delaying has a tail to fade.
    // A bypassed graph must come back from prepare as a bypass.
    const bool live = delaying_;
    std::vector<float> held = lastOut_;
    prepared_ = false;
    lookahead_ = 0;
    gain_ = 1.0f;
    history_.clear();
    truePeak_.clear();
    allowed_.clear();
    delay_.clear();
    gainDelay_.clear();
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || maxBlock <= 0 || channels <= 0) {
        passedAudio_ = false;
        delaying_ = false;
        return;
    }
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
    sampleTarget_ = ceiling_ / kReconstructionMargin;
    // The attack has to finish inside the delay, or the peak leaves early.
    const double attackSamples = std::min(
        std::max(1.0, EqParams::kLimiterAttackSeconds * sampleRate),
        static_cast<double>(look));
    const double releaseSamples = std::max(1.0, EqParams::kLimiterReleaseSeconds * sampleRate);
    attackStep_ = static_cast<float>(1.0 / attackSamples);
    releaseStep_ = static_cast<float>(1.0 / releaseSamples);
    attackSpan_ = std::max(1, static_cast<int>(std::ceil(attackSamples)));
    holdSamples_ = std::max(1, static_cast<int>(std::lround(EqParams::kLimiterHoldSeconds * sampleRate)));
    designKernel();
    history_.assign(static_cast<std::size_t>(channels) * kTaps, 0.0f);
    truePeak_.assign(static_cast<std::size_t>(maxBlock), 0.0f);
    allowed_.assign(static_cast<std::size_t>(maxBlock), 1.0f);
    delay_.assign(static_cast<std::size_t>(look) * static_cast<std::size_t>(channels), 0.0f);
    gainDelay_.assign(static_cast<std::size_t>(look), 1.0f);
    lastOut_.assign(static_cast<std::size_t>(channels), 0.0f);
    scratch_.assign(static_cast<std::size_t>(maxBlock) * static_cast<std::size_t>(channels), 0.0f);
    envelope_.assign(static_cast<std::size_t>(maxBlock + look), 1.0f);
    delayNext_.assign(delay_.size(), 0.0f);
    gainNext_.assign(gainDelay_.size(), 1.0f);
    delayPos_ = 0;
    holdLeft_ = 0;
    bypassFade_ = 0;
    engageFade_ = 0;
    resetFade_ = 0;
    delaying_ = false;
    passedAudio_ = false;
    prepared_ = true;
    // A rate change throws away the old delay. Fade from the last output
    // sample instead of stepping to silence.
    if (live && static_cast<int>(held.size()) == channels) {
        lastOut_ = held;
        resetFade_ = look;
        delaying_ = true;
        passedAudio_ = true;
    }
}

void TruePeakLimiter::reset() noexcept {
    gain_ = 1.0f;
    holdLeft_ = 0;
    delayPos_ = 0;
    bypassFade_ = 0;
    engageFade_ = 0;
    resetFade_ = 0;
    delaying_ = false;
    passedAudio_ = false;
    std::fill(history_.begin(), history_.end(), 0.0f);
    std::fill(delay_.begin(), delay_.end(), 0.0f);
    std::fill(gainDelay_.begin(), gainDelay_.end(), 1.0f);
    std::fill(lastOut_.begin(), lastOut_.end(), 0.0f);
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
    if (!prepared_ || interleaved == nullptr || frames <= 0 || channels != channels_ ||
        frames > maxBlock_ || lookahead_ <= 0) {
        return;
    }
    if (!enabled) {
        if (delaying_ && bypassFade_ == 0) bypassFade_ = lookahead_;
        const int32_t L = lookahead_;
        for (int32_t frame = 0; frame < frames; ++frame) {
            const int32_t pos = delayPos_;
            if (bypassFade_ > 0) {
                const float dryMix = 1.0f - static_cast<float>(bypassFade_ - 1) / static_cast<float>(L);
                float* sample = interleaved + static_cast<std::ptrdiff_t>(frame * channels);
                for (int32_t channel = 0; channel < channels; ++channel) {
                    const float dry = sample[channel];
                    const float delayed = delay_[static_cast<std::size_t>(pos * channels + channel)];
                    const float mixed = (1.0f - dryMix) * delayed + dryMix * dry;
                    delay_[static_cast<std::size_t>(pos * channels + channel)] = dry;
                    sample[channel] = mixed;
                    lastOut_[static_cast<std::size_t>(channel)] = mixed;
                }
                gainDelay_[static_cast<std::size_t>(pos)] = 1.0f;
                if (--bypassFade_ == 0) delaying_ = false;
            } else {
                float* sample = interleaved + static_cast<std::ptrdiff_t>(frame * channels);
                for (int32_t channel = 0; channel < channels; ++channel) {
                    delay_[static_cast<std::size_t>(pos * channels + channel)] = sample[channel];
                    lastOut_[static_cast<std::size_t>(channel)] = sample[channel];
                }
                gainDelay_[static_cast<std::size_t>(pos)] = 1.0f;
            }
            delayPos_ = pos + 1 == L ? 0 : pos + 1;
        }
        gain_ = 1.0f;
        holdLeft_ = 0;
        passedAudio_ = true;
        captureHistory(interleaved, frames);
        return;
    }
    if (!delaying_) {
        delaying_ = true;
        if (passedAudio_) engageFade_ = lookahead_;
    }
    const float blockPeak = scan(interleaved, frames);
    (void)blockPeak;
    captureHistory(interleaved, frames);
    constexpr float kFullScale = 1.0f;
    const int32_t L = lookahead_;
    std::copy_n(interleaved, static_cast<std::size_t>(frames * channels), scratch_.begin());
    for (int32_t i = 0; i < L; ++i) {
        envelope_[static_cast<std::size_t>(i)] =
            gainDelay_[static_cast<std::size_t>((delayPos_ + i) % L)];
    }
    for (int32_t frame = 0; frame < frames; ++frame) {
        const float prev = envelope_[static_cast<std::size_t>(L - 1 + frame)];
        const float peak = truePeak_[static_cast<std::size_t>(frame)];
        float target = 1.0f;
        if (std::isfinite(peak) && peak > kFullScale) {
            target = sampleTarget_ / peak;
            if (!(target > 0.0f) || target > 1.0f) target = 1.0f;
        }
        float scheduled = prev;
        if (target < prev) {
            scheduled = target;
            holdLeft_ = holdSamples_;
        } else if (holdLeft_ > 0 && target > prev) {
            --holdLeft_;
            scheduled = prev;
        } else if (target <= prev) {
            scheduled = prev;
            holdLeft_ = holdSamples_;
        } else {
            scheduled = prev + releaseStep_;
            if (scheduled > target) scheduled = target;
            if (scheduled > 1.0f) scheduled = 1.0f;
            if (target >= 1.0f && scheduled + releaseStep_ >= 1.0f) scheduled = 1.0f;
        }
        envelope_[static_cast<std::size_t>(L + frame)] = scheduled;
    }
    const int envelopeCount = L + frames;
    for (int i = envelopeCount - 2; i >= 0; --i) {
        float capGain = envelope_[static_cast<std::size_t>(i + 1)] + attackStep_;
        if (capGain > 1.0f) capGain = 1.0f;
        if (envelope_[static_cast<std::size_t>(i)] > capGain) {
            envelope_[static_cast<std::size_t>(i)] = capGain;
        }
    }
    for (int32_t frame = 0; frame < frames; ++frame) {
        const float gExit = envelope_[static_cast<std::size_t>(frame)];
        float* sample = interleaved + static_cast<std::ptrdiff_t>(frame * channels);
        for (int32_t channel = 0; channel < channels; ++channel) {
            float delayed;
            if (frame < L) {
                const int slot = (delayPos_ + frame) % L;
                delayed = delay_[static_cast<std::size_t>(slot * channels_ + channel)];
            } else {
                delayed = scratch_[static_cast<std::size_t>((frame - L) * channels + channel)];
            }
            const float dry = scratch_[static_cast<std::size_t>(frame * channels + channel)];
            float shaped = gExit == 1.0f ? delayed : delayed * gExit;
            if (resetFade_ > 0) {
                const float blend = 1.0f - static_cast<float>(resetFade_) / static_cast<float>(L);
                shaped = (1.0f - blend) * lastOut_[static_cast<std::size_t>(channel)] + blend * shaped;
            }
            if (engageFade_ > 0) {
                const float blend = 1.0f - static_cast<float>(engageFade_) / static_cast<float>(L);
                shaped = (1.0f - blend) * dry + blend * shaped;
            }
            sample[channel] = shaped;
            lastOut_[static_cast<std::size_t>(channel)] = shaped;
        }
        if (resetFade_ > 0) --resetFade_;
        if (engageFade_ > 0) --engageFade_;
    }
    if (frames >= L) {
        for (int32_t i = 0; i < L; ++i) {
            const int source = frames - L + i;
            for (int32_t channel = 0; channel < channels; ++channel) {
                delay_[static_cast<std::size_t>(i * channels_ + channel)] =
                    scratch_[static_cast<std::size_t>(source * channels + channel)];
            }
            gainDelay_[static_cast<std::size_t>(i)] = envelope_[static_cast<std::size_t>(frames + i)];
        }
        delayPos_ = 0;
    } else {
        const int32_t oldKeep = L - frames;
        for (int32_t i = 0; i < L; ++i) {
            for (int32_t channel = 0; channel < channels; ++channel) {
                const float value = i < oldKeep
                    ? delay_[static_cast<std::size_t>(((delayPos_ + frames + i) % L) * channels_ + channel)]
                    : scratch_[static_cast<std::size_t>((i - oldKeep) * channels + channel)];
                delayNext_[static_cast<std::size_t>(i * channels_ + channel)] = value;
            }
            gainNext_[static_cast<std::size_t>(i)] = envelope_[static_cast<std::size_t>(frames + i)];
        }
        delay_.swap(delayNext_);
        gainDelay_.swap(gainNext_);
        delayPos_ = 0;
    }
    gain_ = envelope_[static_cast<std::size_t>(L + frames - 1)];
    passedAudio_ = true;
}

}  // namespace howl
