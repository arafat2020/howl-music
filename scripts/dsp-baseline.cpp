#include "howl/dsp/graphic_eq.h"
#include "howl/dsp/process_graph.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <vector>

namespace {

constexpr int blockFrames = 256;
constexpr double inputPeak = 0.8;
using Block = std::array<float, blockFrames * 2>;
using Clock = std::chrono::steady_clock;

void fillTone(Block& block, int start, int rate, double frequency) {
    for (int frame = 0; frame < blockFrames; ++frame) {
        const auto sample = static_cast<float>(
            inputPeak * std::sin(2.0 * std::numbers::pi * frequency * (start + frame) / rate));
        block[2 * frame] = sample;
        block[2 * frame + 1] = sample;
    }
}

void measure(int rate, double frequency, howl::EqState settings, bool bypass, const char* name) {
    howl::ProcessGraph graph;
    graph.prepare(rate, blockFrames, 2);
    if (!graph.applyEqState(settings)) std::abort();
    graph.setBypassed(bypass);

    Block block{};
    double inputEnergy = 0;
    double outputEnergy = 0;
    double peak = 0;
    double sampleError = 0;
    int overs = 0;
    for (int start = 0; start < 2 * rate; start += blockFrames) {
        fillTone(block, start, rate, frequency);
        const auto source = block;
        graph.process(block.data(), blockFrames);
        for (int frame = 0; frame < blockFrames && start + frame < 2 * rate; ++frame) {
            if (start + frame < rate) continue;  // One second to settle low bands.
            const double input = source[2 * frame];
            const double output = block[2 * frame];
            if (!std::isfinite(output)) std::abort();
            inputEnergy += input * input;
            outputEnergy += output * output;
            peak = std::max(peak, std::abs(output));
            sampleError = std::max(sampleError, std::abs(output - input));
            overs += std::abs(output) > 1.0;
        }
    }
    std::cout << rate << ',' << name << ',' << frequency << ','
              << 10 * std::log10(outputEnergy / inputEnergy) << ',' << peak << ','
              << overs << ',' << sampleError << '\n';
}

void measureTransition(int rate) {
    howl::ProcessGraph graph;
    graph.prepare(rate, blockFrames, 2);
    if (!graph.applyEqState({12, {}})) std::abort();
    double previous = 1;
    double maxStep = 0;
    int reached = 0;
    const double target = std::pow(10., 12. / 20.);
    for (int frame = 0; frame < rate / 10; ++frame) {
        std::array<float, 2> sample{0.1f, 0.1f};
        graph.process(sample.data(), 1);
        const double gain = sample[0] / 0.1f;
        maxStep = std::max(maxStep, std::abs(gain - previous));
        if (reached == 0 && std::abs(gain - target) < 1e-5) reached = frame + 1;
        previous = gain;
    }
    std::cout << "# transition rate=" << rate << " preamp_frames=" << reached
              << " max_linear_gain_step=" << maxStep << '\n';
}

void measurePresetTransition(int rate) {
    howl::ProcessGraph graph;
    graph.prepare(rate, blockFrames, 2);
    howl::EqState preset{};
    preset.bandsDb[5] = 12;  // 1 kHz center.
    if (!graph.applyEqState(preset)) std::abort();

    Block block{};
    double onsetError = 0;
    double settledEnergy = 0;
    double sourceEnergy = 0;
    for (int start = 0; start < rate / 5; start += blockFrames) {
        fillTone(block, start + rate / 4000, rate, 1000);
        const auto source = block;
        graph.process(block.data(), blockFrames);
        if (start == 0) onsetError = std::abs(block.front() - source.front());
        for (int frame = 0; frame < blockFrames; ++frame) {
            if (start + frame < rate / 10 || start + frame >= rate / 5) continue;
            const double output = block[2 * frame];
            const double input = source[2 * frame];
            if (!std::isfinite(output)) std::abort();
            settledEnergy += output * output;
            sourceEnergy += input * input;
        }
    }
    std::cout << "# preset rate=" << rate << " onset_abs_delta=" << onsetError
              << " settled_gain_db=" << 10 * std::log10(settledEnergy / sourceEnergy) << '\n';
}

void measureTiming(int rate) {
    howl::ProcessGraph graph;
    graph.prepare(rate, blockFrames, 2);
    howl::EqState preset{0, {}};
    preset.bandsDb.fill(6);
    Block source{};
    fillTone(source, 0, rate, 1000);
    std::vector<double> times;
    times.reserve(4000);
    for (int blockIndex = 0; blockIndex < 4200; ++blockIndex) {
        if (blockIndex % 16 == 0) {
            for (auto& gain : preset.bandsDb) gain = -gain;
            if (!graph.applyEqState(preset)) std::abort();
        }
        auto block = source;
        const auto start = Clock::now();
        graph.process(block.data(), blockFrames);
        const auto elapsed = Clock::now() - start;
        if (!std::isfinite(block.back())) std::abort();
        if (blockIndex >= 200) {
            times.push_back(std::chrono::duration<double, std::micro>(elapsed).count());
        }
    }
    std::sort(times.begin(), times.end());
    std::cout << "# timing rate=" << rate << " frames=" << blockFrames
              << " p50_us=" << times[1999] << " p99_us=" << times[3959]
              << " max_us=" << times.back() << '\n';
}

}  // namespace

int main() {
    std::cout << "# backend=" << howl::ProcessGraph::backendName() << '\n';
    std::cout << "rate_hz,scenario,frequency_hz,gain_db,peak_linear,over_full_scale_frames,max_delta_from_input\n";
    for (int rate : {44100, 48000}) {
        howl::EqState boost{0, {}};
        boost.bandsDb.fill(12);
        measure(rate, 1000, boost, true, "bypass_with_boost");
        measure(rate, 1000, {}, false, "flat");
        for (std::size_t band = 0; band < howl::kEqBandCount; ++band) {
            howl::EqState single{};
            single.bandsDb[band] = 12;
            measure(rate, howl::GraphicEq::kBandCentersHz[band], single, false, "single_band");
        }
        for (double frequency : howl::GraphicEq::kBandCentersHz) {
            measure(rate, frequency, boost, false, "all_boosted");
        }
        measureTransition(rate);
        measurePresetTransition(rate);
        measureTiming(rate);
    }
}
