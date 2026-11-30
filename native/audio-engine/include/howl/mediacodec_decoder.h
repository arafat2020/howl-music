#pragma once

#include "howl/decoder.h"

#include <cstdint>
#include <string>
#include <vector>

namespace howl {

/**
 * Android MediaExtractor + MediaCodec decoder (Tier B).
 *
 * Opens MPEG audio (MP3) from a filesystem path, outputs interleaved stereo
 * Float32 (mono sources are upmixed). Worker/control thread only.
 * Host builds get a stub that always fails open.
 */
class MediaCodecDecoder final : public IDecoder {
public:
    MediaCodecDecoder() = default;
    ~MediaCodecDecoder() override;

    Status open(const char* path) override;
    void close() override;
    bool isOpen() const override;

    AudioFormat format() const override;
    int64_t frameCount() const override;
    int64_t positionFrames() const override;

    Status read(float* interleavedOut, int32_t maxFrames, int32_t* framesRead) override;
    Status seek(int64_t frameIndex) override;

private:
#if defined(__ANDROID__)
    Status configureFromExtractor();
    Status feedInput();
    Status drainOutput(float* interleavedOut, int32_t maxFrames, int32_t* framesWritten);
    void releaseCodec();
    void clearPendingPcm();

    void* extractor_{nullptr};  // AMediaExtractor*
    void* codec_{nullptr};      // AMediaCodec*
    bool sawInputEos_{false};
    bool sawOutputEos_{false};
    bool codecStarted_{false};
    int32_t sourceChannels_{0};
    bool pcmFloat_{false};
    std::vector<float> pending_;  // interleaved stereo leftovers
    size_t pendingOffset_{0};
#endif

    std::string path_;
    AudioFormat format_{};
    int64_t frameCount_{0};
    int64_t positionFrames_{0};
};

}  // namespace howl
