#include "black_echo_wasapi.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <string_view>
#include <vector>

namespace {
using namespace black::echo;
int failures = 0;
int checks = 0;
void Check(bool ok, const char* message) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
void Contracts() {
    MixerV1 mixer;
    const auto initial = PlayWasapiV1(mixer, 1);
    Check(!initial && initial.stage == WasapiStageV1::InvalidRequest &&
          initial.mixedFrames == 0 && initial.submittedFrames == 0, "unprepared mixer");
    Check(mixer.Prepare(48000, 2), "prepare");
    const std::array<float, 2> data{.25f, -.25f};
    VoiceHandleV1 voice{};
    Check(mixer.Start({data, 48000, PcmChannelsV1::Mono}, {}, voice), "start");
    for (const auto count : {std::uint64_t{0}, std::uint64_t{48000} *
             kMaxWasapiPlaybackSecondsV1 + 1, (std::numeric_limits<std::uint64_t>::max)()}) {
        const auto invalid = PlayWasapiV1(mixer, count);
        Check(!invalid && invalid.stage == WasapiStageV1::InvalidRequest &&
              invalid.result != 0 && invalid.mixedFrames == 0 && invalid.submittedFrames == 0 &&
              !invalid.drained && mixer.IsActive(voice), "invalid count leaves mixer untouched");
    }
    std::array<float, 4> out{};
    Check(mixer.Render(out) && out == std::array<float, 4>{.25f,.25f,-.25f,-.25f},
          "exact unchanged cursor");
    Check(!mixer.IsActive(voice), "voice finished");
    Check(std::string_view(WasapiStageNameV1(WasapiStageV1::Complete)) == "complete", "stage name");
    std::cout << (failures ? "FAIL " : "PASS ") << checks
              << " WASAPI contract checks (no endpoint opened)\n";
}

// A single quiet, windowed 440-Hz diagnostic signal, not music.
// No recording, no modifications to endpoint/session volume or mute state.
int Device(std::uint32_t rate) {
    const std::size_t frames = rate / 2;
    const std::size_t fade = rate / 50;
    std::vector<float> clip(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const double envelope = std::min({1.0, double(i)/fade, double(frames - 1 - i)/fade});
        clip[i] = static_cast<float>(0.06 * envelope *
            std::sin(2.0 * std::numbers::pi_v<double> * 440.0 * double(i) / rate));
    }
    MixerV1 mixer;
    VoiceHandleV1 voice{};
    if (!mixer.Prepare(rate, 4) || !mixer.Start({clip, rate, PcmChannelsV1::Mono}, {}, voice))
        return 1;
    const auto result = PlayWasapiV1(mixer, frames);
    std::cout << "WASAPI stage=" << WasapiStageNameV1(result.stage)
              << " HRESULT=0x" << std::hex << static_cast<std::uint32_t>(result.result) << std::dec
              << " rate=" << result.sampleRate << " buffer=" << result.endpointBufferFrames
              << " mixRate=" << result.endpointMixRate << " mixChannels=" << result.endpointMixChannels
              << " mixed=" << result.mixedFrames << " submitted=" << result.submittedFrames
              << " packets=" << result.packets << " events=" << result.events
              << " emptyPadding=" << result.emptyPaddingWhileStreaming
              << " streamLatency100ns=" << result.streamLatency100ns
              << " drained=" << result.drained << '\n';
    if (result.endpointUnavailable) {
        std::cout << "SKIP: no default Windows render endpoint\n";
        return 77;
    }
    if (!result || result.mixedFrames != frames || result.submittedFrames != frames ||
        result.packets == 0 || result.endpointBufferFrames == 0 || mixer.IsActive(voice))
        return 1;
    std::cout << "PASS: actual Windows shared endpoint accepted and drained PCM (not acoustic capture)\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--device") return Device(48000);
    if (argc == 2 && std::string_view(argv[1]) == "--device-44100") return Device(44100);
    if (argc != 1) { std::cerr << "usage: black_echo_wasapi_tests [--device|--device-44100]\n"; return 2; }
    Contracts();
    return failures ? 1 : 0;
}
