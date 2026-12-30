#pragma once

#include "black_echo.h"
#include "black_echo_control.h"
#include <cstdint>

namespace black::echo {

// Windows shared-mode default output. This synchronous finite-stream
// foundation is intended for a dedicated audio-owner thread, not the editor
// render/UI thread. Caller must serialize all mixer operations. It does not
// change device selection, system volume, system mute or persistent session settings.
enum class WasapiStageV1 : std::uint8_t {
    Complete, InvalidRequest, ComInitialization, DeviceEnumerator, Endpoint,
    ActivateClient, EventCreation, InitializeStream, ConfigureEvent, BufferSize,
    RenderService, Padding, AcquireBuffer, Mix, ReleaseBuffer, Start, Wait,
    Deadline, Stop, Reset
};

struct WasapiPlaybackV1 {
    WasapiStageV1 stage = WasapiStageV1::InvalidRequest;
    std::int32_t result = 0; // HRESULT on Windows, including failure reason
    std::uint32_t sampleRate = 0;
    std::uint32_t endpointBufferFrames = 0;
    std::uint32_t endpointMixRate = 0; // zero if unavailable
    std::uint16_t endpointMixChannels = 0;
    std::uint64_t streamLatency100ns = 0; // reported by WASAPI; not measured latency
    bool streamLatencyReported = false;  // distinguishes unavailable from zero
    std::int32_t streamLatencyResult = 0; // HRESULT if queried
    std::uint64_t renderedBlocks = 0;
    std::uint64_t maxOwnerBlockNanoseconds = 0; // controls + Render, excludes driver I/O
    std::uint64_t ownerBlocksOverBudget = 0;   // compared to block duration, not underruns
    std::uint64_t mixedFrames = 0;
    std::uint64_t submittedFrames = 0;
    std::uint64_t packets = 0;
    std::uint64_t events = 0;
    std::uint64_t emptyPaddingWhileStreaming = 0; // diagnostic, not measured underruns
    bool drained = false; // shared queue observed empty (may be reset; see discardedFrames)
    bool endpointUnavailable = false;
    bool injectedFailure = false; // only the explicitly invoked native test seam
    bool stoppedByRequest = false;
    bool cancelledBeforeStart = false; // no Start call after cancellation was observed
    std::uint64_t discardedFrames = 0; // Reset confirmed queued frames discarded, not played
    std::uint64_t commandsApplied = 0;
    std::uint64_t commandsRejected = 0;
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
// Continuous until control.RequestStop() or endpoint failure. Execute on a
// dedicated owner thread with the prepared mixer and single-session queue.
// The producer may enqueue commands concurrently, but must not touch the mixer.
// Shutdown stops submitting after any in-flight packet, drains the shared queue
// (bounded watchdog), stops all voices, releases the endpoint and publishes
// Finished (rejects new controls). Before Start, cancellation discards/reset
// any initial buffered packet rather than starting audible playback.
// No auto-reopen. Pending commands may be abandoned.
// The caller owns thread creation, result publication and joining. All clips
// referenced by queued/active commands must remain alive through the join.
[[nodiscard]] WasapiPlaybackV1 StreamWasapiV1(MixerV1& mixer,
                                              AudioControlV1& control) noexcept;
[[nodiscard]] const char* WasapiStageNameV1(WasapiStageV1 stage) noexcept;

// Opt-in, bounded recovery of transient endpoint failures. Retries reuse one
// claimed owner and mixer state, but never replay previously mixed frames.
// Time spent disconnected does not advance the mixer; gaps are possible.
inline constexpr std::uint32_t kMaxWasapiReopensV1 = 8;
inline constexpr std::uint32_t kMaxWasapiRetryDelayMillisecondsV1 = 5000;
struct WasapiRecoveryOptionsV1 {
    std::uint32_t maxReopens = 3;
    std::uint32_t retryDelayMilliseconds = 100;
};
struct WasapiRecoveryResultV1 {
    WasapiPlaybackV1 terminal{}; // last attempted endpoint; not aggregate drain
    WasapiPlaybackV1 lastFailure{}; // last failed endpoint, if failures != 0
    std::uint32_t attempts = 0;
    std::uint32_t failures = 0;
    std::uint64_t mixedFrames = 0, submittedFrames = 0;
    std::uint64_t commandsApplied = 0, commandsRejected = 0;
    // Upper bound on frames from failed attempts whose delivery is uncertain;
    // includes frames that may actually have played. Not measured dropouts.
    std::uint64_t mixedFramesInFailedAttempts = 0;
    bool stoppedWhileRecovering = false;
    bool retryBudgetExhausted = false;
};
[[nodiscard]] bool IsRetryableWasapiFailureV1(const WasapiPlaybackV1& result) noexcept;
// Invalid options or duplicate ownership reject without touching the mixer.
// The same queue stays claimed through retries; final exit stops all voices.
// No hardware reset, endpoint override, or change of system volume.
[[nodiscard]] WasapiRecoveryResultV1 StreamWasapiRecoveringV1(
    MixerV1& mixer, AudioControlV1& control, WasapiRecoveryOptionsV1 options = {}) noexcept;

} // namespace black::echo
