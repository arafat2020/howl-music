#include "howl/audio_output.h"

#include "howl/dsp/playback_process.h"
#include "howl/dsp/process_graph.h"
#include "howl/pcm_ring_buffer.h"
#include "howl/sine_osc.h"

#include <oboe/Oboe.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>

namespace {

constexpr double kSineHz = 440.0;
constexpr float kAmplitude = 0.5f;

}  // namespace

namespace howl {

struct AudioOutput::Impl : public oboe::AudioStreamDataCallback,
                           public oboe::AudioStreamErrorCallback {
    explicit Impl(const std::atomic<bool>& enabled) : analysisEnabled(enabled) {}

    const std::atomic<bool>& analysisEnabled;
    LevelMeter meter;
    std::shared_ptr<oboe::AudioStream> stream;
    SineOsc osc;
    int32_t channels = 2;
    OutputMode mode = OutputMode::Sine;
    PcmRingBuffer* ring = nullptr;
    static_assert(std::atomic<ProcessGraph*>::is_always_lock_free);
    std::atomic<ProcessGraph*> graph{nullptr};
    std::atomic<int64_t>* positionFrames = nullptr;
    std::atomic<bool> paused{false};

    std::atomic<int64_t> callbackCount{0};
    std::atomic<int32_t> lastFramesPerCallback{0};
    std::atomic<int64_t> underrunCount{0};
    std::atomic<int64_t> errorCount{0};
    std::atomic<bool> useRingUnderruns{false};

    oboe::DataCallbackResult onAudioReady(
        oboe::AudioStream* audioStream,
        void* audioData,
        int32_t numFrames) override {
        // REALTIME: no alloc, no log, no JNI, no locks on the ring/graph path.
        callbackCount.fetch_add(1, std::memory_order_relaxed);
        lastFramesPerCallback.store(numFrames, std::memory_order_relaxed);

        auto* out = static_cast<float*>(audioData);
        const auto sampleCount = static_cast<std::size_t>(numFrames) * channels;
        const bool analyze = analysisEnabled.load(std::memory_order_relaxed);

        if (paused.load(std::memory_order_acquire)) {
            std::memset(out, 0, sampleCount * sizeof(float));
            if (analyze) meter.clear();
            return oboe::DataCallbackResult::Continue;
        }

        if (mode == OutputMode::Ring && ring != nullptr) {
            const int32_t got = ring->pop(out, numFrames);
            if (got > 0 && positionFrames != nullptr) {
                positionFrames->fetch_add(got, std::memory_order_relaxed);
            }
            if (got < numFrames) {
                const int32_t samples = (numFrames - got) * channels;
                std::memset(
                    out + got * channels,
                    0,
                    static_cast<size_t>(samples) * sizeof(float));
                underrunCount.fetch_add(1, std::memory_order_relaxed);
            }
            // Graph after pop: process only frames that contain audio.
            // processPlaybackBuffer is bound to the 3-argument process overload
            // and takes this stream's channel count.
            auto* activeGraph = graph.load(std::memory_order_acquire);
            if (activeGraph != nullptr && got > 0) {
                processPlaybackBuffer(*activeGraph, out, got, channels);
            }
            if (analyze) meter.publish(out, sampleCount);
            return oboe::DataCallbackResult::Continue;
        }

        if (audioStream != nullptr) {
            auto xruns = audioStream->getXRunCount();
            if (xruns) {
                underrunCount.store(
                    static_cast<int64_t>(xruns.value()),
                    std::memory_order_relaxed);
            }
        }
        for (int32_t frame = 0; frame < numFrames; ++frame) {
            const float sample = osc.next(kAmplitude);
            for (int32_t ch = 0; ch < channels; ++ch) {
                out[frame * channels + ch] = sample;
            }
        }
        if (analyze) meter.publish(out, sampleCount);
        return oboe::DataCallbackResult::Continue;
    }

    void onErrorAfterClose(oboe::AudioStream* /*stream*/, oboe::Result /*error*/) override {
        errorCount.fetch_add(1, std::memory_order_relaxed);
    }
};

AudioOutput::AudioOutput(const std::atomic<bool>& analysisEnabled)
    : impl_(std::make_unique<Impl>(analysisEnabled)) {}

AudioOutput::~AudioOutput() {
    (void)stop();
}

void AudioOutput::setOutputMode(OutputMode mode, PcmRingBuffer* ring) {
    impl_->mode = mode;
    impl_->ring = ring;
    impl_->useRingUnderruns.store(mode == OutputMode::Ring, std::memory_order_relaxed);
}

void AudioOutput::setPositionFrames(std::atomic<int64_t>* positionFrames) {
    impl_->positionFrames = positionFrames;
}

void AudioOutput::setProcessGraph(ProcessGraph* graph) {
    impl_->graph.store(graph, std::memory_order_release);
}

void AudioOutput::setPaused(bool paused) {
    impl_->paused.store(paused, std::memory_order_release);
}

bool AudioOutput::isPaused() const {
    return impl_->paused.load(std::memory_order_acquire);
}

Status AudioOutput::start(int32_t requestedSampleRate, bool initiallyPaused) {
    if (impl_->stream && impl_->stream->getState() == oboe::StreamState::Started) {
        return Status::AlreadyRunning;
    }

    if (impl_->mode == OutputMode::Ring && impl_->ring == nullptr) {
        return Status::InvalidState;
    }

    (void)stop();

    impl_->meter.clear();
    impl_->callbackCount.store(0, std::memory_order_relaxed);
    impl_->lastFramesPerCallback.store(0, std::memory_order_relaxed);
    impl_->underrunCount.store(0, std::memory_order_relaxed);
    impl_->errorCount.store(0, std::memory_order_relaxed);
    impl_->paused.store(initiallyPaused, std::memory_order_relaxed);

    oboe::AudioStreamBuilder builder;
    builder.setDirection(oboe::Direction::Output)
        ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
        ->setSharingMode(oboe::SharingMode::Shared)
        ->setFormat(oboe::AudioFormat::Float)
        ->setChannelCount(oboe::ChannelCount::Stereo)
        ->setUsage(oboe::Usage::Media)
        ->setContentType(oboe::ContentType::Music)
        ->setDataCallback(impl_.get())
        ->setErrorCallback(impl_.get());

    if (requestedSampleRate > 0) {
        builder.setSampleRate(requestedSampleRate)
            // QA-OPT: Medium is the resampler Oboe uses when the device rate
            // is not the callback rate. Howl accepts the stream when the
            // callback rate matches the file, even if the hardware rate differs.
            // This is not the EQ clipping bug. It is a separate quality gap.
            ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium);
    }
    oboe::Result result = builder.openStream(impl_->stream);
    if (result != oboe::Result::OK) {
        builder.setPerformanceMode(oboe::PerformanceMode::None);
        result = builder.openStream(impl_->stream);
        if (result != oboe::Result::OK) {
            impl_->stream.reset();
            return Status::DeviceOpenFailed;
        }
    }

    sampleRate_ = impl_->stream->getSampleRate();
    channelCount_ = impl_->stream->getChannelCount();
    framesPerBurst_ = impl_->stream->getFramesPerBurst();
    impl_->channels = channelCount_;

    if (impl_->mode == OutputMode::Ring) {
        if (impl_->ring->channelCount() != channelCount_) {
            impl_->stream->close();
            impl_->stream.reset();
            sampleRate_ = 0;
            channelCount_ = 0;
            framesPerBurst_ = 0;
            return Status::UnsupportedFormat;
        }
    } else {
        impl_->osc.configure(kSineHz, sampleRate_);
    }

    result = impl_->stream->requestStart();
    if (result != oboe::Result::OK) {
        impl_->stream->close();
        impl_->stream.reset();
        sampleRate_ = 0;
        channelCount_ = 0;
        framesPerBurst_ = 0;
        return Status::DeviceOpenFailed;
    }

    return Status::Ok;
}

Status AudioOutput::stop() {
    if (!impl_->stream) {
        return Status::Ok;
    }

    (void)impl_->stream->requestStop();
    (void)impl_->stream->close();
    impl_->stream.reset();
    sampleRate_ = 0;
    channelCount_ = 0;
    framesPerBurst_ = 0;
    impl_->osc = SineOsc{};
    return Status::Ok;
}

bool AudioOutput::isRunning() const {
    return impl_->stream && impl_->stream->getState() == oboe::StreamState::Started;
}

AnalysisSnapshot AudioOutput::analysis() const noexcept {
    return isPaused() ? AnalysisSnapshot{} : impl_->meter.snapshot();
}

void AudioOutput::clearAnalysis() noexcept {
    impl_->meter.clear();
}

void AudioOutput::copyDiagnostics(EngineDiagnostics& out) const {
    out.sample_rate = sampleRate_;
    out.channel_count = channelCount_;
    out.frames_per_burst = framesPerBurst_;
    out.frames_per_callback =
        impl_->lastFramesPerCallback.load(std::memory_order_relaxed);
    out.callback_count = impl_->callbackCount.load(std::memory_order_relaxed);
    out.underrun_count = impl_->underrunCount.load(std::memory_order_relaxed);
    out.error_count = impl_->errorCount.load(std::memory_order_relaxed);

    if (impl_->stream) {
        out.hardware_rate = impl_->stream->getHardwareSampleRate();
        out.device_id = impl_->stream->getDeviceId();
        const auto xruns = impl_->stream->getXRunCount();
        if (xruns && xruns.value() >= 0) {
            out.platform_xruns = xruns.value();
            if (!impl_->useRingUnderruns.load(std::memory_order_relaxed)) {
                out.underrun_count = out.platform_xruns;
            }
        }
        const auto latency = impl_->stream->calculateLatencyMillis();
        if (latency) out.output_latency_ms = static_cast<int32_t>(std::lround(latency.value()));
    }
}

}  // namespace howl
