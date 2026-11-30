#include "howl/mediacodec_decoder.h"

#include <algorithm>
#include <cstring>
#include <memory>

#if defined(__ANDROID__)
#include <android/log.h>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>
#include <sys/stat.h>
#include <unistd.h>

#define HOWL_MC_LOG(...) __android_log_print(ANDROID_LOG_INFO, "HowlMediaCodec", __VA_ARGS__)
#define HOWL_MC_WARN(...) __android_log_print(ANDROID_LOG_WARN, "HowlMediaCodec", __VA_ARGS__)
#endif

namespace howl {

std::unique_ptr<IDecoder> createMediaCodecDecoder() {
    return std::make_unique<MediaCodecDecoder>();
}

MediaCodecDecoder::~MediaCodecDecoder() {
    close();
}

#if !defined(__ANDROID__)

Status MediaCodecDecoder::open(const char*) {
    return Status::UnsupportedFormat;
}

void MediaCodecDecoder::close() {
    path_.clear();
    format_ = {};
    frameCount_ = 0;
    positionFrames_ = 0;
}

bool MediaCodecDecoder::isOpen() const {
    return false;
}

AudioFormat MediaCodecDecoder::format() const {
    return format_;
}

int64_t MediaCodecDecoder::frameCount() const {
    return frameCount_;
}

int64_t MediaCodecDecoder::positionFrames() const {
    return positionFrames_;
}

Status MediaCodecDecoder::read(float*, int32_t, int32_t* framesRead) {
    if (framesRead != nullptr) {
        *framesRead = 0;
    }
    return Status::InvalidState;
}

Status MediaCodecDecoder::seek(int64_t) {
    return Status::InvalidState;
}

#else  // __ANDROID__

namespace {

constexpr int64_t kTimeoutUs = 10'000;
constexpr int32_t kMaxFeedAttempts = 8;

void int16ToStereoFloat(const int16_t* src, int32_t sourceChannels, int32_t frames, float* dst) {
    for (int32_t i = 0; i < frames; ++i) {
        if (sourceChannels == 1) {
            const float s = src[i] / 32768.0f;
            dst[i * 2] = s;
            dst[i * 2 + 1] = s;
        } else {
            dst[i * 2] = src[i * 2] / 32768.0f;
            dst[i * 2 + 1] = src[i * 2 + 1] / 32768.0f;
        }
    }
}

void floatToStereoFloat(const float* src, int32_t sourceChannels, int32_t frames, float* dst) {
    for (int32_t i = 0; i < frames; ++i) {
        if (sourceChannels == 1) {
            const float s = src[i];
            dst[i * 2] = s;
            dst[i * 2 + 1] = s;
        } else {
            dst[i * 2] = src[i * 2];
            dst[i * 2 + 1] = src[i * 2 + 1];
        }
    }
}

bool looksLikeMpegAudio(const char* mime) {
    if (mime == nullptr) {
        return false;
    }
    return std::strcmp(mime, "audio/mpeg") == 0 || std::strcmp(mime, "audio/mpeg-L1") == 0 ||
           std::strcmp(mime, "audio/mpeg-L2") == 0 || std::strcmp(mime, "audio/mp3") == 0 ||
           std::strcmp(mime, "audio/x-mpeg") == 0 || std::strcmp(mime, "audio/x-mp3") == 0;
}

}  // namespace

void MediaCodecDecoder::clearPendingPcm() {
    pending_.clear();
    pendingOffset_ = 0;
}

void MediaCodecDecoder::releaseCodec() {
    if (codec_ != nullptr) {
        auto* codec = static_cast<AMediaCodec*>(codec_);
        if (codecStarted_) {
            AMediaCodec_stop(codec);
            codecStarted_ = false;
        }
        AMediaCodec_delete(codec);
        codec_ = nullptr;
    }
    if (extractor_ != nullptr) {
        AMediaExtractor_delete(static_cast<AMediaExtractor*>(extractor_));
        extractor_ = nullptr;
    }
    sawInputEos_ = false;
    sawOutputEos_ = false;
    sourceChannels_ = 0;
    pcmFloat_ = false;
    clearPendingPcm();
}

void MediaCodecDecoder::close() {
    releaseCodec();
    path_.clear();
    format_ = {};
    frameCount_ = 0;
    positionFrames_ = 0;
}

bool MediaCodecDecoder::isOpen() const {
    return codec_ != nullptr && extractor_ != nullptr;
}

AudioFormat MediaCodecDecoder::format() const {
    return format_;
}

int64_t MediaCodecDecoder::frameCount() const {
    return frameCount_;
}

int64_t MediaCodecDecoder::positionFrames() const {
    return positionFrames_;
}

Status MediaCodecDecoder::configureFromExtractor() {
    auto* extractor = static_cast<AMediaExtractor*>(extractor_);
    const size_t trackCount = AMediaExtractor_getTrackCount(extractor);
    size_t audioTrack = trackCount;
    const char* mime = nullptr;
    AMediaFormat* trackFormat = nullptr;

    for (size_t i = 0; i < trackCount; ++i) {
        AMediaFormat* fmt = AMediaExtractor_getTrackFormat(extractor, i);
        if (fmt == nullptr) {
            continue;
        }
        const char* trackMime = nullptr;
        if (!AMediaFormat_getString(fmt, AMEDIAFORMAT_KEY_MIME, &trackMime) || trackMime == nullptr) {
            AMediaFormat_delete(fmt);
            continue;
        }
        if (std::strncmp(trackMime, "audio/", 6) != 0) {
            AMediaFormat_delete(fmt);
            continue;
        }
        // Prefer MPEG audio; accept the first audio track as fallback for odd containers.
        if (looksLikeMpegAudio(trackMime) || audioTrack == trackCount) {
            if (trackFormat != nullptr) {
                AMediaFormat_delete(trackFormat);
            }
            trackFormat = fmt;
            mime = trackMime;
            audioTrack = i;
            if (looksLikeMpegAudio(trackMime)) {
                break;
            }
            continue;
        }
        AMediaFormat_delete(fmt);
    }

    if (trackFormat == nullptr || audioTrack == trackCount || mime == nullptr) {
        return Status::UnsupportedFormat;
    }
    if (!looksLikeMpegAudio(mime)) {
        AMediaFormat_delete(trackFormat);
        return Status::UnsupportedFormat;
    }

    if (AMediaExtractor_selectTrack(extractor, audioTrack) != AMEDIA_OK) {
        AMediaFormat_delete(trackFormat);
        return Status::IoError;
    }

    int32_t sampleRate = 0;
    int32_t channelCount = 0;
    AMediaFormat_getInt32(trackFormat, AMEDIAFORMAT_KEY_SAMPLE_RATE, &sampleRate);
    AMediaFormat_getInt32(trackFormat, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channelCount);
    // Some MP3 tracks omit channel count until the first decoded frame.
    if (channelCount < 1 || channelCount > 2) {
        channelCount = 2;
    }
    if (sampleRate <= 0) {
        HOWL_MC_WARN("MP3 track missing sample rate mime=%s", mime);
        AMediaFormat_delete(trackFormat);
        return Status::UnsupportedFormat;
    }

    int64_t durationUs = 0;
    AMediaFormat_getInt64(trackFormat, AMEDIAFORMAT_KEY_DURATION, &durationUs);

    AMediaCodec* codec = AMediaCodec_createDecoderByType(mime);
    if (codec == nullptr) {
        HOWL_MC_WARN("createDecoderByType failed mime=%s", mime);
        AMediaFormat_delete(trackFormat);
        return Status::UnsupportedFormat;
    }
    if (AMediaCodec_configure(codec, trackFormat, nullptr, nullptr, 0) != AMEDIA_OK) {
        HOWL_MC_WARN("AMediaCodec_configure failed mime=%s", mime);
        AMediaCodec_delete(codec);
        AMediaFormat_delete(trackFormat);
        return Status::UnsupportedFormat;
    }
    AMediaFormat_delete(trackFormat);

    if (AMediaCodec_start(codec) != AMEDIA_OK) {
        HOWL_MC_WARN("AMediaCodec_start failed mime=%s", mime);
        AMediaCodec_delete(codec);
        return Status::IoError;
    }

    codec_ = codec;
    codecStarted_ = true;
    sourceChannels_ = channelCount;
    format_.sampleRate = sampleRate;
    format_.channelCount = 2;  // always stereo float out (mono upmixed)
    format_.bitsPerSample = 16;
    format_.sampleType = SampleType::Int16;
    format_.codec = SourceCodec::Mp3;
    frameCount_ = durationUs > 0
                      ? (durationUs * static_cast<int64_t>(sampleRate) + 500'000) / 1'000'000
                      : 0;
    HOWL_MC_LOG("opened mime=%s rate=%d ch_src=%d frames=%lld", mime, sampleRate, channelCount,
                static_cast<long long>(frameCount_));
    positionFrames_ = 0;
    sawInputEos_ = false;
    sawOutputEos_ = false;
    clearPendingPcm();
    return Status::Ok;
}

Status MediaCodecDecoder::open(const char* path) {
    if (path == nullptr || path[0] == '\0') {
        return Status::NullHandle;
    }
    close();

    const int fd = ::open(path, O_RDONLY);
    if (fd < 0) {
        HOWL_MC_WARN("open(%s) errno failed", path);
        return Status::FileOpenFailed;
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0 || st.st_size <= 0) {
        HOWL_MC_WARN("fstat/empty path=%s size=%lld", path, static_cast<long long>(st.st_size));
        ::close(fd);
        return Status::FileOpenFailed;
    }

    AMediaExtractor* extractor = AMediaExtractor_new();
    if (extractor == nullptr) {
        ::close(fd);
        return Status::IoError;
    }
    // FD is more reliable than path for app-private staged cache files.
    const media_status_t set =
        AMediaExtractor_setDataSourceFd(extractor, fd, 0, static_cast<off64_t>(st.st_size));
    ::close(fd);
    if (set != AMEDIA_OK) {
        HOWL_MC_WARN("setDataSourceFd failed path=%s size=%lld status=%d", path,
                     static_cast<long long>(st.st_size), static_cast<int>(set));
        AMediaExtractor_delete(extractor);
        return Status::FileOpenFailed;
    }
    extractor_ = extractor;
    path_ = path;

    const Status configured = configureFromExtractor();
    if (configured != Status::Ok) {
        HOWL_MC_WARN("configure failed path=%s status=%d", path, static_cast<int>(configured));
        close();
        return configured;
    }
    return Status::Ok;
}

Status MediaCodecDecoder::feedInput() {
    if (sawInputEos_ || codec_ == nullptr || extractor_ == nullptr) {
        return Status::Ok;
    }
    auto* codec = static_cast<AMediaCodec*>(codec_);
    auto* extractor = static_cast<AMediaExtractor*>(extractor_);

    const ssize_t inputIndex = AMediaCodec_dequeueInputBuffer(codec, kTimeoutUs);
    if (inputIndex < 0) {
        return Status::Ok;
    }

    size_t bufferSize = 0;
    uint8_t* buffer = AMediaCodec_getInputBuffer(codec, static_cast<size_t>(inputIndex), &bufferSize);
    if (buffer == nullptr || bufferSize == 0) {
        return Status::IoError;
    }

    const ssize_t sampleSize = AMediaExtractor_readSampleData(extractor, buffer, bufferSize);
    if (sampleSize < 0) {
        if (AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(inputIndex), 0, 0, 0,
                                         AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != AMEDIA_OK) {
            return Status::IoError;
        }
        sawInputEos_ = true;
        return Status::Ok;
    }

    const int64_t timeUs = AMediaExtractor_getSampleTime(extractor);
    if (AMediaCodec_queueInputBuffer(codec, static_cast<size_t>(inputIndex), 0,
                                     static_cast<size_t>(sampleSize), timeUs, 0) != AMEDIA_OK) {
        return Status::IoError;
    }
    AMediaExtractor_advance(extractor);
    return Status::Ok;
}

Status MediaCodecDecoder::drainOutput(float* interleavedOut, int32_t maxFrames, int32_t* framesWritten) {
    *framesWritten = 0;
    if (codec_ == nullptr) {
        return Status::InvalidState;
    }
    auto* codec = static_cast<AMediaCodec*>(codec_);

    // Flush pending stereo floats first.
    if (pendingOffset_ < pending_.size()) {
        const size_t pendingFrames = (pending_.size() - pendingOffset_) / 2;
        const size_t take = std::min(pendingFrames, static_cast<size_t>(maxFrames));
        std::memcpy(interleavedOut, pending_.data() + pendingOffset_, take * 2 * sizeof(float));
        pendingOffset_ += take * 2;
        if (pendingOffset_ >= pending_.size()) {
            clearPendingPcm();
        }
        *framesWritten = static_cast<int32_t>(take);
        positionFrames_ += static_cast<int64_t>(take);
        return Status::Ok;
    }

    AMediaCodecBufferInfo info{};
    const ssize_t outputIndex = AMediaCodec_dequeueOutputBuffer(codec, &info, kTimeoutUs);
    if (outputIndex == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
        return Status::Ok;
    }
    if (outputIndex == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        AMediaFormat* outFormat = AMediaCodec_getOutputFormat(codec);
        if (outFormat != nullptr) {
            int32_t channels = sourceChannels_;
            int32_t rate = format_.sampleRate;
            AMediaFormat_getInt32(outFormat, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
            AMediaFormat_getInt32(outFormat, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
            int32_t pcmEncoding = 0;
            if (AMediaFormat_getInt32(outFormat, "pcm-encoding", &pcmEncoding)) {
                // 4 == ENCODING_PCM_FLOAT on Android.
                pcmFloat_ = (pcmEncoding == 4);
                format_.sampleType = pcmFloat_ ? SampleType::Float32 : SampleType::Int16;
                format_.bitsPerSample = pcmFloat_ ? 32 : 16;
            }
            if (channels >= 1 && channels <= 2) {
                sourceChannels_ = channels;
            }
            if (rate > 0) {
                format_.sampleRate = rate;
            }
            AMediaFormat_delete(outFormat);
        }
        return Status::Ok;
    }
    if (outputIndex == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) {
        return Status::Ok;
    }
    if (outputIndex < 0) {
        return Status::IoError;
    }

    if ((info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0) {
        sawOutputEos_ = true;
    }

    size_t outSize = 0;
    uint8_t* outBuf = AMediaCodec_getOutputBuffer(codec, static_cast<size_t>(outputIndex), &outSize);
    const int32_t bytesPerSample = pcmFloat_ ? 4 : 2;
    const int32_t frameBytes = bytesPerSample * sourceChannels_;
    int32_t frames = 0;
    if (outBuf != nullptr && info.size > 0 && frameBytes > 0) {
        frames = info.size / frameBytes;
    }

    if (frames > 0 && outBuf != nullptr) {
        const uint8_t* pcm = outBuf + info.offset;
        if (frames <= maxFrames) {
            if (pcmFloat_) {
                floatToStereoFloat(reinterpret_cast<const float*>(pcm), sourceChannels_, frames,
                                   interleavedOut);
            } else {
                int16ToStereoFloat(reinterpret_cast<const int16_t*>(pcm), sourceChannels_, frames,
                                   interleavedOut);
            }
            *framesWritten = frames;
            positionFrames_ += frames;
        } else {
            // Fill request, stash the rest as stereo float.
            if (pcmFloat_) {
                floatToStereoFloat(reinterpret_cast<const float*>(pcm), sourceChannels_, maxFrames,
                                   interleavedOut);
            } else {
                int16ToStereoFloat(reinterpret_cast<const int16_t*>(pcm), sourceChannels_, maxFrames,
                                   interleavedOut);
            }
            *framesWritten = maxFrames;
            positionFrames_ += maxFrames;

            const int32_t leftover = frames - maxFrames;
            pending_.resize(static_cast<size_t>(leftover) * 2);
            pendingOffset_ = 0;
            if (pcmFloat_) {
                floatToStereoFloat(reinterpret_cast<const float*>(pcm) + maxFrames * sourceChannels_,
                                   sourceChannels_, leftover, pending_.data());
            } else {
                int16ToStereoFloat(reinterpret_cast<const int16_t*>(pcm) + maxFrames * sourceChannels_,
                                   sourceChannels_, leftover, pending_.data());
            }
        }
    }

    if (AMediaCodec_releaseOutputBuffer(codec, static_cast<size_t>(outputIndex), false) != AMEDIA_OK) {
        return Status::IoError;
    }
    return Status::Ok;
}

Status MediaCodecDecoder::read(float* interleavedOut, int32_t maxFrames, int32_t* framesRead) {
    if (framesRead != nullptr) {
        *framesRead = 0;
    }
    if (!isOpen() || interleavedOut == nullptr || maxFrames < 0) {
        return Status::NullHandle;
    }
    if (maxFrames == 0) {
        return Status::Ok;
    }

    int32_t total = 0;
    while (total < maxFrames && !sawOutputEos_) {
        int32_t got = 0;
        Status st = drainOutput(interleavedOut + total * 2, maxFrames - total, &got);
        if (st != Status::Ok) {
            return st;
        }
        if (got > 0) {
            total += got;
            continue;
        }
        // Need more compressed input / wait for codec.
        for (int attempt = 0; attempt < kMaxFeedAttempts && !sawInputEos_; ++attempt) {
            st = feedInput();
            if (st != Status::Ok) {
                return st;
            }
        }
        if (sawInputEos_ && got == 0) {
            // One more drain pass after EOS input; if still empty, we're done.
            st = drainOutput(interleavedOut + total * 2, maxFrames - total, &got);
            if (st != Status::Ok) {
                return st;
            }
            if (got > 0) {
                total += got;
                continue;
            }
            if (sawOutputEos_ || pendingOffset_ >= pending_.size()) {
                break;
            }
        }
    }

    if (framesRead != nullptr) {
        *framesRead = total;
    }
    return Status::Ok;
}

Status MediaCodecDecoder::seek(int64_t frameIndex) {
    if (!isOpen()) {
        return Status::InvalidState;
    }
    if (frameIndex < 0 || (frameCount_ > 0 && frameIndex > frameCount_)) {
        return Status::InvalidState;
    }
    if (format_.sampleRate <= 0) {
        return Status::InvalidState;
    }

    auto* extractor = static_cast<AMediaExtractor*>(extractor_);
    auto* codec = static_cast<AMediaCodec*>(codec_);
    const int64_t timeUs =
        (frameIndex * 1'000'000 + format_.sampleRate / 2) / static_cast<int64_t>(format_.sampleRate);
    if (AMediaExtractor_seekTo(extractor, timeUs, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC) != AMEDIA_OK) {
        return Status::IoError;
    }
    if (AMediaCodec_flush(codec) != AMEDIA_OK) {
        return Status::IoError;
    }
    sawInputEos_ = false;
    sawOutputEos_ = false;
    clearPendingPcm();
    positionFrames_ = frameIndex;
    return Status::Ok;
}

#endif  // __ANDROID__

}  // namespace howl
