#pragma once

#include "black_echo.h"
#include <cstdint>

namespace black::echo {

// Windows shared-mode default output. This synchronous finite-stream
// foundation is intended for a dedicated audio-owner thread, not the editor
// render/UI thread. Caller must serialize all mixer operations. It does not
// change device selection, system volume, mute or persistent session settings.
enum class WasapiStageV1 : std::uint8_t {
    Complete, InvalidRequest, ComInitialization, DeviceEnumerator, Endpoint,
    ActivateClient, EventCreation, InitializeStream, ConfigureEvent, BufferSize,
    RenderService, Padding, AcquireBuffer, Mix, ReleaseBuffer, Start, Wait,
    Deadline, Stop
};

struct WasapiPlaybackV1 {
    WasapiStageV1 stage = WasapiStageV1::InvalidRequest;
    std::int32_t result = 0; // HRESULT on Windows, including failure reason
    std::uint32_t sampleRate = 0;
    std::uint32_t endpointBufferFrames = 0;
    std::uint32_t endpointMixRate = 0; // zero if unavailable
    std::uint16_t endpointMixChannels = 0;
    std::uint64_t streamLatency100ns = 0; // reported by WASAPI; not measured latency
    std::uint64_t mixedFrames = 0;
    std::uint64_t submittedFrames = 0;
    std::uint32_t packets = 0;
    std::uint32_t events = 0;
    std::uint32_t emptyPaddingWhileStreaming = 0; // diagnostic, not measured underruns
    bool drained = false; // shared software queue observed empty
    bool endpointUnavailable = false;
    [[nodiscard]] explicit operator bool() const noexcept {
        return stage == WasapiStageV1::Complete && drained;
    }
};

inline constexpr std::uint32_t kMaxWasapiPlaybackSecondsV1 = 600;

// Render exactly frameCount frames from the prepared mixer at its sample rate.
// WASAPI handles shared-mode PCM conversion. Reject zero/oversized requests
// before touching the device or advancing the mixer. Once playback begins,
// errors can leave the mixer advanced; mixed/submitted counts remain explicit.
// Event waits are bounded; the deadline is duration plus five seconds, not a
// claim that every OS/driver call is cancellable. No device restart or
// hotplug recovery, no concurrent control, no exclusive-mode access.
// Defined by the Windows-only black_echo_wasapi target.
[[nodiscard]] WasapiPlaybackV1 PlayWasapiV1(MixerV1& mixer,
                                            std::uint64_t frameCount) noexcept;
[[nodiscard]] const char* WasapiStageNameV1(WasapiStageV1 stage) noexcept;

} // namespace black::echo
