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

    bool isPrepared() const;

    double sampleRate() const;
    int32_t maxBlockSize() const;
    int32_t channelCount() const;

    /**
     * In-place process interleaved Float32 (L R L R …).
     * Identity when bypassed or when all gain settings are flat.
     *
     * channelCount < 0 uses the count from prepare(). Any other count that
     * does not match prepare() is rejected and the buffer is left unchanged.
     * Blocks larger than the prepared maximum are processed in prepared-sized
     * pieces. A length more than 32 prepared blocks is rejected.
     */
    void process(float* interleaved, int32_t frames, int32_t channelCount = -1);

    /** Non-RT: which backend compiled in. */
    static const char* backendName();

private:
    struct Impl;
    Impl* impl_;  // opaque; allocated in ctor (control), never in process()
};

}  // namespace howl
