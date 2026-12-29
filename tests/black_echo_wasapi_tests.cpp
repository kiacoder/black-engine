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
#include <chrono>
#include <thread>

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
    AudioControlV1 control;
    control.RequestStop();
    const auto stopped=StreamWasapiV1(mixer,control);
    Check(stopped && stopped.stoppedByRequest && stopped.mixedFrames==0 &&
          !control.StreamRunning(), "pre-stopped continuous stream does not open endpoint");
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
// Real producer/owner interaction, opt-in. A low-level periodic diagnostic
// signal starts, changes gain/pan, stops, then drains the shared queue.
int Continuous() {
    constexpr std::uint32_t rate=48000;
    std::array<float,rate/10> clip{};
    for (std::size_t i=0;i<clip.size();++i)
        clip[i]=static_cast<float>(0.025*std::sin(2.0*std::numbers::pi_v<double>*440.0*double(i)/rate));
    ValidatedPcmClipV1 token;
    MixerV1 mixer;
    AudioControlV1 control;
    if (!ValidatePcmClipV1({clip,rate,PcmChannelsV1::Mono},token) || !mixer.Prepare(rate,4))
        return 1;
    WasapiPlaybackV1 result;
    std::atomic<bool> done{false};
    std::thread owner([&]{
        result=StreamWasapiV1(mixer,control);
        done.store(true,std::memory_order_release);
    });
    using namespace std::chrono_literals;
    const auto readyDeadline=std::chrono::steady_clock::now()+3s;
    while (!control.StreamRunning() && !done.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now()<readyDeadline) std::this_thread::sleep_for(5ms);
    bool accepted=control.StreamRunning();
    if (accepted) {
        accepted=control.TryStart(0,token,{1,0,true});
        std::this_thread::sleep_for(180ms);
        accepted=control.TrySetParams(0,{.5f,1,true}) && accepted;
        std::this_thread::sleep_for(180ms);
        accepted=control.TryStop(0) && accepted;
        std::this_thread::sleep_for(100ms);
    }
    control.RequestStop();
    owner.join();
    std::cout << "continuous stage=" << WasapiStageNameV1(result.stage)
              << " frames=" << result.submittedFrames << " mixed=" << result.mixedFrames
              << " commands=" << result.commandsApplied << '/' << result.commandsRejected
              << " stopped=" << result.stoppedByRequest << " drained=" << result.drained << '\n';
    if (result.endpointUnavailable) return 77;
    if (!accepted || !result || !result.stoppedByRequest || result.commandsApplied!=3 ||
        result.commandsRejected!=0 || result.submittedFrames<rate/4 ||
        result.mixedFrames!=result.submittedFrames || control.StreamRunning() ||
        mixer.ActiveVoiceCount()!=0) return 1;
    std::cout << "PASS: continuous owner-thread playback with concurrent game controls\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--device") return Device(48000);
    if (argc == 2 && std::string_view(argv[1]) == "--device-44100") return Device(44100);
    if (argc == 2 && std::string_view(argv[1]) == "--continuous") return Continuous();
    if (argc != 1) { std::cerr << "usage: black_echo_wasapi_tests [--device|--device-44100|--continuous]\n"; return 2; }
    Contracts();
    return failures ? 1 : 0;
}
