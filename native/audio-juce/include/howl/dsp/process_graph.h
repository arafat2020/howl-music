#pragma once

#include "howl/dsp/eq_state.h"

#include <cstdint>

namespace howl {

/**
 * DSP graph with a smoothed preamp followed by a graphic equalizer.
 *
 * Call prepare / reset / setBypassed while processing is stopped.
 * Audio callback: process() only — no heap alloc, no locks, no I/O.
 *
 * JUCE types stay inside the .cpp (or disabled via HOWL_WITH_JUCE=0).
 */
class ProcessGraph {
public:
    ProcessGraph();
    ~ProcessGraph();

    ProcessGraph(const ProcessGraph&) = delete;
    ProcessGraph& operator=(const ProcessGraph&) = delete;

    /**
     * Allocate/prepare node state for the given stream.
     * Call from the control thread before audio starts (or on rate change).
     */
    void prepare(double sampleRate, int32_t maxBlockSize, int32_t channelCount);

    /** Clear smoothed state; safe on control thread. */
    void reset();

    /**
     * Thread-safe target update. Finite dB values clamp to [-24, +12].
     * enableAutoHeadroom turns the trim on without clearing the other bands.
     */
    bool setTargetGainDb(float gainDb, bool enableAutoHeadroom = false) noexcept;

    /**
     * Thread-safe update. Band order matches GraphicEq::kBandCentersHz.
     * enableAutoHeadroom turns the trim on without clearing the other bands.
     */
    bool setEqBandGainDb(int32_t band, float gainDb, bool enableAutoHeadroom = false) noexcept;

    /** Validate and publish all targets together. Invalid states leave all targets intact. */
    bool applyEqState(const EqState& state) noexcept;
    bool applyDspSettings(const DspSettings& settings) noexcept;
    void resetEqToFlat() noexcept;

    void setBypassed(bool bypassed);
    bool isBypassed() const;

    /** Attenuation requested by the last settings snapshot consumed by the graph. */
    float headroomAttenuationDb() const noexcept;

    /**
     * Sample-peak guard observation since the last reset.
     * minimumGain is the smallest gain the guard applied. 1 means it did not reduce.
     * samplesUnder1Db counts frames whose reduction was strictly under 1 dB.
     * Read after process() returns; the audio thread is the writer.
     */
    struct LimiterObservation {
        float minimumGain = 1.0f;
        std::uint64_t samples = 0;
        std::uint64_t samplesUnder1Db = 0;
    };

    void resetLimiterObservation() noexcept;
    LimiterObservation limiterObservation() const noexcept;

    bool isPrepared() const;

    double sampleRate() const;
    int32_t maxBlockSize() const;
    int32_t channelCount() const;

    /**
     * In-place process interleaved Float32 (L R L R …).
     * Identity when bypassed or when all gain settings are flat.
     *
     * A channelCount that does not match prepare() is rejected and the buffer
     * is left unchanged. Blocks larger than the prepared maximum are processed
     * in prepared-sized pieces. A length more than 32 prepared blocks is rejected.
     */
    void process(float* interleaved, int32_t frames, int32_t channelCount);

    /**
     * Assumes the buffer was interleaved at the channel count from prepare().
     * Pass the buffer's own channel count to the 3-argument overload instead.
     */
    [[deprecated("Pass the buffer channel count. This overload assumes prepare()'s channel count.")]]
    void process(float* interleaved, int32_t frames);

    /** Non-RT: which backend compiled in. */
    static const char* backendName();

private:
    struct Impl;
    Impl* impl_;  // opaque; allocated in ctor (control), never in process()
};

}  // namespace howl
