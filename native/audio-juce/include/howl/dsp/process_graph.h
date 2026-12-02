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

    /** Thread-safe target update. Finite dB values clamp to [-24, +12]. */
    bool setTargetGainDb(float gainDb) noexcept;

    /** Thread-safe update. Band order matches GraphicEq::kBandCentersHz. */
    bool setEqBandGainDb(int32_t band, float gainDb) noexcept;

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
     */
    void process(float* interleaved, int32_t frames);

    /** Non-RT: which backend compiled in. */
    static const char* backendName();

private:
    struct Impl;
    Impl* impl_;  // opaque; allocated in ctor (control), never in process()
};

}  // namespace howl
