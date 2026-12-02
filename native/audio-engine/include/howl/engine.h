#pragma once

#include "howl/analysis_snapshot.h"
#include "howl/diagnostics.h"
#include "howl/dsp/process_graph.h"
#include "howl/engine_api.h"
#include "howl/queue.h"
#include "howl/status.h"
#include "howl/transport.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>

#if defined(__ANDROID__)
#include "howl/audio_output.h"
#include "howl/decode_worker.h"
#include "howl/pcm_ring_buffer.h"
#include <thread>
#endif

namespace howl {

enum class PlayMode : int32_t {
    Sine = 0,
    File = 1,
};

/**
 * Playback engine (Phase 2.5: queue handoff + transport).
 *
 * Control thread: prepare/start/stop/load/queue/pause/resume/seek/transport.
 * Audio callback: pop or silence only — never decode, seek, flush, or queue ops.
 */
class Engine final {
public:
    static std::unique_ptr<Engine> create();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) = delete;
    Engine& operator=(Engine&&) = delete;

    ~Engine();

    Status prepare();
    Status start();
    Status stop();

    Status setPlayMode(PlayMode mode);

    /**
     * Probe path, clear queue, enqueue as sole item (backward-compatible).
     * Invalid while Running/Stopping.
     */
    Status load(const char* path);

    /** Append a validated stereo WAV path. OK while Running. */
    Status enqueue(const char* path);
    Status clearQueue();
    Status playAt(int index);
    Status next();
    Status previous();
    Status setPreampGainDb(float gainDb) noexcept;
    Status setEqBandGainDb(int32_t band, float gainDb) noexcept;
    Status applyEqState(const EqState& state) noexcept;
    void resetEqToFlat() noexcept;

    /**
     * Prepare the playback process graph at an explicit rate.
     * The Android stream does this when the device opens. Host and offline
     * renders call it before processPlaybackBlock.
     */
    Status preparePlaybackGraph(double sampleRate, int32_t maxBlockSize, int32_t channelCount);

    /** In-place interleaved render through the prepared playback graph. */
    void processPlaybackBlock(float* interleaved, int32_t frames);
    Status setRepeatMode(RepeatMode mode);

    int queueSize() const;
    int currentIndex() const;
    RepeatMode repeatMode() const;

    /** Pause output (silence, no ring pop). Engine stays Running. */
    Status pause();
    /** Resume after pause. */
    Status resume();

    /** Absolute seek in PCM frames (File mode). Flushes ring. */
    Status seekFrames(int64_t frameIndex);
    /** Absolute seek in milliseconds. */
    Status seekMs(int64_t positionMs);

    PlayMode playMode() const;
    EngineState state() const;
    bool isPaused() const;
    TransportSnapshot transport() const;
    Status enableGaplessTransport();
    Status setGaplessNext(const char* path, int64_t token, int64_t acknowledged);
    EngineDiagnostics diagnostics() const;
    void setAnalysisEnabled(bool enabled);
    AnalysisSnapshot analysis() const;

    static const char* version();

private:
    Engine();

    Status probeAndStore(const char* path);
    Status syncLoadedFromQueue();

#if defined(__ANDROID__)
    Status changeTrack(const std::string& path);
    Status handleEofAdvance();
    Status stopPlayback();
    void startQueueWatch();
    void stopQueueWatch();
    void queueWatchMain();
#endif

    mutable std::mutex mutex_;
    EngineState state_{EngineState::Idle};
    PlayMode playMode_{PlayMode::Sine};
    std::string loadedPath_;
    QueueController queue_;
    std::atomic<bool> paused_{false};
    std::atomic<int64_t> positionFrames_{0};
    int64_t durationFrames_{0};
    int32_t fileSampleRate_{0};
    AudioFormat loadedFormat_;
    ProcessGraph processGraph_;

#if defined(__ANDROID__)
    static constexpr int32_t kRingCapacityFrames = 16384;
    static constexpr int32_t kRingChannels = 2;

    std::unique_ptr<PcmRingBuffer> ring_;
    std::unique_ptr<DecodeWorker> worker_;
    bool gaplessTransport_{false};
    std::atomic<bool> analysisEnabled_{false};
    std::unique_ptr<AudioOutput> output_;

    std::thread queueWatchThread_;
    std::atomic<bool> queueWatchRunning_{false};
    std::atomic<bool> trackChanging_{false};

    void prepareProcessGraphLocked();
#endif
};

}  // namespace howl
