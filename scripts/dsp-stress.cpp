#include "howl/dsp/process_graph.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

int main(int argc, char** argv) {
    const char scenario = argc > 1 ? argv[1][0] : 'X';
    if (argc > 2 || (scenario != 'A' && scenario != 'B' && scenario != 'X')) {
        std::fputs("Usage: dsp-stress [A|B|X] (X alternates snapshots)\n", stderr);
        return 1;
    }
    constexpr int frames = 256;
    constexpr int blocks = 4200;
    howl::ProcessGraph graph;
    for (int rate : {44100, 48000}) {
        graph.prepare(rate, frames, 2);
        howl::DspSettings a{}, b{};
        a.mode = b.mode = howl::EqMode::Parametric;
        a.autoHeadroom = b.autoHeadroom = true;
        a.preampDb = b.preampDb = 12;
        a.parametricBands[0] = {howl::ParametricFilterType::LowShelf, 200, 10, 0.8};
        a.parametricBands[1] = {howl::ParametricFilterType::Peak, 500, 12, 2};
        a.parametricBands[2] = {howl::ParametricFilterType::HighShelf, 1600, -4, 1};
        a.parametricBandCount = b.parametricBandCount = 3;
        b.parametricBands = a.parametricBands;
        b.parametricBands[0].gainDb = -6;
        b.parametricBands[1].frequencyHz = 1300;
        b.parametricBands[1].gainDb = -8;
        b.parametricBands[2].gainDb = 10;
        // Start with a settled snapshot before scoring the isolated impulse.
        if (!graph.applyDspSettings(scenario == 'B' ? b : a)) return 1;
        std::array<float, frames * 2> samples{};
        for (int i = 0; i < 10; ++i) graph.process(samples.data(), frames);
        samples[0] = samples[1] = 0.99f;
        graph.process(samples.data(), frames);
        float impulsePeak = 0;
        for (float sample : samples) impulsePeak = std::max(impulsePeak, std::abs(sample));
        graph.reset();

        std::vector<double> times;
        times.reserve(blocks);
        float peak = 0;
        long overs = 0;
        for (int block = 0; block < blocks; ++block) {
            if (scenario == 'X' && block % 2 == 0 && !graph.applyDspSettings(block % 4 == 0 ? a : b)) return 2;
            for (int frame = 0; frame < frames; ++frame) {
                const int offset = block * frames + frame;
                const double t = 2 * std::numbers::pi * offset / rate;
                const float source = offset % 997 == 0 ? 0.99f :
                    static_cast<float>(0.49 * (std::sin(500 * t) + std::sin(1300 * t)));
                samples[2 * frame] = samples[2 * frame + 1] = source;
            }
            const auto begin = std::chrono::steady_clock::now();
            graph.process(samples.data(), frames);
            const auto end = std::chrono::steady_clock::now();
            if (block >= 200) {
                times.push_back(std::chrono::duration<double, std::micro>(end - begin).count());
            }
            for (int i = 0; i < frames; ++i) {
                if (!std::isfinite(samples[i * 2])) return 3;
                peak = std::max(peak, std::abs(samples[i * 2]));
                overs += std::abs(samples[i * 2]) > 1;
            }
        }
        std::sort(times.begin(), times.end());
        std::printf("rate=%d impulse_peak=%.6f fixture_peak=%.6f over_frames=%ld p50_us=%.3f p99_us=%.3f\n",
                    rate, impulsePeak, peak, overs, times[1999], times[3959]);
    }
}
