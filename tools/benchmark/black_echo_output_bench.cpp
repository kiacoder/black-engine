// Standalone CPU block benchmark, synthetic PCM; no audio endpoint or real-time guarantee.
#include "black_echo.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string_view>

int main(int argc, char** argv) {
    using namespace black::echo;
    const std::string_view mode = argc > 1 ? argv[1] : "unity";
    if (mode != "unity" && mode != "gain" && mode != "mute" && mode != "ramp") return 2;
    constexpr unsigned frames = 256, blocks = 1024;
    std::array<float, 4096> pcm{};
    for (unsigned i = 0; i < pcm.size(); ++i)
        pcm[i] = static_cast<float>(static_cast<int>(i % 31) - 15) / 32.0f;
    MixerV1 mixer;
    if (!mixer.Prepare(48000, 64)) return 3;
    for (unsigned i = 0; i < 64; ++i) {
        VoiceParamsV1 p{};
        p.gain = 1.0f / 64.0f; p.loop = true;
        VoiceHandleV1 h{};
        if (!mixer.Start({pcm,48000,PcmChannelsV1::Mono},p,h)) return 4;
    }
#ifndef BLACK_ECHO_BENCH_LEGACY
    if (mode == "gain" && !mixer.SetOutputGain({.5f,0})) return 5;
    if (mode == "mute" && !mixer.SetOutputMuted(true)) return 5;
#else
    if (mode != "unity") return 5;
#endif
    std::array<float, frames * 2> out{};
    std::array<double, blocks> us{};
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned i = 0; i < blocks + 128; ++i) {
#ifndef BLACK_ECHO_BENCH_LEGACY
        if (mode == "ramp" && !mixer.SetOutputGain({i % 2 ? .5f : 1.0f,20})) return 5;
#endif
        const auto start = std::chrono::steady_clock::now();
        if (!mixer.Render(out)) return 6;
        const auto end = std::chrono::steady_clock::now();
        if (i < 128) continue;
        us[i - 128] = std::chrono::duration<double,std::micro>(end-start).count();
        for (float v : out) { hash ^= std::bit_cast<std::uint32_t>(v); hash *= 1099511628211ull; }
    }
    std::sort(us.begin(),us.end());
    std::printf("%.*s p50_us=%.3f p95_us=%.3f p99_us=%.3f hash=%016llx\n",
                static_cast<int>(mode.size()),mode.data(),us[blocks/2],us[blocks*95/100],
                us[blocks*99/100],static_cast<unsigned long long>(hash));
}
