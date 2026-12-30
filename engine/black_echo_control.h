#pragma once

#include "black_echo.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace black::echo {

inline constexpr std::uint32_t kAudioControlCapacityV1 = 128;
inline constexpr std::uint32_t kAudioControlBatchV1 = 32;

enum class AudioSessionStateV1 : std::uint32_t { Unclaimed, Starting, Running, Finished, Recovering };

struct AudioControlReceiptV1 {
    std::uint32_t applied = 0;
    std::uint32_t rejected = 0;
};

// One producer (game/editor) and one consumer (audio owner), one session.
// Commands use logical IDs 0..63, separate from the mixer's generation handles.
// Queue admission is not execution confirmation; the consumer reports receipts.
// Full queue or a stop request rejects new commands without overwriting old ones.
// Clip storage is immutable and must live until the audio owner has joined,
// including clips in pending commands. No freeing/validation scans are needed
// on the audio thread. No allocations or mutexes in queue operations.
// Do not move, destroy, reset or share a queue across multiple producers /
// consumers while either side uses it. The stop flag is sticky and independent
// of queue capacity. Pending commands may be abandoned at session shutdown.
class AudioControlV1 final {
public:
    AudioControlV1() noexcept = default;
    AudioControlV1(const AudioControlV1&) = delete;
    AudioControlV1& operator=(const AudioControlV1&) = delete;

    [[nodiscard]] bool TryStart(std::uint32_t id, ValidatedPcmClipV1 clip,
                                VoiceParamsV1 params = {}) noexcept;
    [[nodiscard]] bool TrySetParams(std::uint32_t id, VoiceParamsV1 params) noexcept;
    [[nodiscard]] bool TryStop(std::uint32_t id) noexcept;
    [[nodiscard]] bool TryRelease(std::uint32_t id) noexcept;
    [[nodiscard]] bool TryStopAll() noexcept;
    [[nodiscard]] bool TrySetRoomReverb(RoomReverbParamsV1 params) noexcept;
    [[nodiscard]] bool TrySetOutputGain(OutputGainParamsV1 params) noexcept;
    // Independent of the bounded FIFO: latest mute intent wins at the next
    // owner boundary. Identical/replaced intents coalesce; previously submitted
    // audio cannot be recalled. Not an instantaneous physical mute guarantee.
    [[nodiscard]] bool TrySetOutputMuted(bool muted, std::uint32_t unmuteMilliseconds=0) noexcept;
    void RequestStop() noexcept { stop_.store(true, std::memory_order_release); }
    [[nodiscard]] bool StopRequested() const noexcept { return stop_.load(std::memory_order_acquire); }
    [[nodiscard]] AudioSessionStateV1 SessionState() const noexcept {
        return static_cast<AudioSessionStateV1>(session_.load(std::memory_order_acquire));
    }
    [[nodiscard]] bool StreamRunning() const noexcept { return SessionState() == AudioSessionStateV1::Running; }
    // A real playback backend must claim this one-session queue before touching
    // the mixer. Every terminal path must finish it; use a fresh queue after
    // terminal failure or stop, only after the previous owner joins. A bounded
    // recovery may retain this same claimed queue until the session ends.
    [[nodiscard]] bool TryClaimStreamFromOwner() noexcept;
    void FinishStreamFromOwner() noexcept;
    // Owner only, after releasing a failed endpoint while retaining the mixer.
    void SetStreamRecoveringFromOwner() noexcept;

    // Consumer only. Processes at most 32 commands from the published prefix,
    // plus one coalesced mute intent; rejects duplicate or missing active IDs.
    [[nodiscard]] AudioControlReceiptV1 ApplyPending(MixerV1& mixer) noexcept;
    // Historical owner publication remains available; true marks Running
    // (also claims a manually managed unclaimed session); false finishes it.
    void SetStreamRunningFromOwner(bool running) noexcept;

private:
    enum class Kind : std::uint8_t { Start, Params, Stop, StopAll, Release, RoomReverb, OutputGain };
    struct Command {
        Kind kind = Kind::StopAll;
        std::uint32_t id = 0;
        ValidatedPcmClipV1 clip{};
        VoiceParamsV1 params{};
        RoomReverbParamsV1 room{};
        OutputGainParamsV1 output{};
    };
    static constexpr std::uint32_t kRingSize = kAudioControlCapacityV1 + 1;
    [[nodiscard]] bool Push(Command command) noexcept;
    static constexpr std::uint32_t Next(std::uint32_t i) noexcept { return (i+1) % kRingSize; }

    std::array<Command, kRingSize> commands_{};
    std::array<VoiceHandleV1, kMaxVoicesV1> voiceIds_{};
    std::atomic<std::uint32_t> read_{0};
    std::atomic<std::uint32_t> write_{0};
    std::atomic<bool> stop_{false};
    std::atomic<std::uint32_t> session_{static_cast<std::uint32_t>(AudioSessionStateV1::Unclaimed)};
    static constexpr std::uint32_t kNoMuteIntent=0xffffffffu;
    static constexpr std::uint32_t kMuteIntent=0x80000000u;
    std::atomic<std::uint32_t> muteIntent_{kNoMuteIntent};
    // Consumer-only receipt of latest intent; the queue itself is single-session.
    std::uint32_t appliedMuteIntent_=kNoMuteIntent;
};
} // namespace black::echo
