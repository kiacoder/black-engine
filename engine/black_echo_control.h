#pragma once

#include "black_echo.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace black::echo {

inline constexpr std::uint32_t kAudioControlCapacityV1 = 128;
inline constexpr std::uint32_t kAudioControlBatchV1 = 32;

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
    void RequestStop() noexcept { stop_.store(true, std::memory_order_release); }
    [[nodiscard]] bool StopRequested() const noexcept { return stop_.load(std::memory_order_acquire); }
    [[nodiscard]] bool StreamRunning() const noexcept { return running_.load(std::memory_order_acquire); }

    // Consumer only. Processes at most 32 commands from the published prefix,
    // with an explicit reject for duplicate active IDs / missing active voices.
    [[nodiscard]] AudioControlReceiptV1 ApplyPending(MixerV1& mixer) noexcept;
    void SetStreamRunningFromOwner(bool running) noexcept {
        running_.store(running, std::memory_order_release);
    }

private:
    enum class Kind : std::uint8_t { Start, Params, Stop, StopAll, Release, RoomReverb };
    struct Command {
        Kind kind = Kind::StopAll;
        std::uint32_t id = 0;
        ValidatedPcmClipV1 clip{};
        VoiceParamsV1 params{};
        RoomReverbParamsV1 room{};
    };
    static constexpr std::uint32_t kRingSize = kAudioControlCapacityV1 + 1;
    [[nodiscard]] bool Push(Command command) noexcept;
    static constexpr std::uint32_t Next(std::uint32_t i) noexcept { return (i+1) % kRingSize; }

    std::array<Command, kRingSize> commands_{};
    std::array<VoiceHandleV1, kMaxVoicesV1> voiceIds_{};
    std::atomic<std::uint32_t> read_{0};
    std::atomic<std::uint32_t> write_{0};
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
};
} // namespace black::echo
