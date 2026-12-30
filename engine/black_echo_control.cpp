#include "black_echo_control.h"

namespace black::echo {
namespace {
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);
} // namespace

bool AudioControlV1::TryClaimStreamFromOwner() noexcept {
    auto expected = static_cast<std::uint32_t>(AudioSessionStateV1::Unclaimed);
    return session_.compare_exchange_strong(expected,
        static_cast<std::uint32_t>(AudioSessionStateV1::Starting),
        std::memory_order_acq_rel, std::memory_order_acquire);
}

void AudioControlV1::FinishStreamFromOwner() noexcept {
    stop_.store(true, std::memory_order_release);
    session_.store(static_cast<std::uint32_t>(AudioSessionStateV1::Finished),
                   std::memory_order_release);
}

void AudioControlV1::SetStreamRunningFromOwner(bool running) noexcept {
    if (!running) { FinishStreamFromOwner(); return; }
    auto expected = session_.load(std::memory_order_acquire);
    if (expected == static_cast<std::uint32_t>(AudioSessionStateV1::Unclaimed) ||
        expected == static_cast<std::uint32_t>(AudioSessionStateV1::Starting) ||
        expected == static_cast<std::uint32_t>(AudioSessionStateV1::Recovering)) {
        (void)session_.compare_exchange_strong(expected,
            static_cast<std::uint32_t>(AudioSessionStateV1::Running),
            std::memory_order_acq_rel, std::memory_order_acquire);
    }
}

void AudioControlV1::SetStreamRecoveringFromOwner() noexcept {
    auto expected = session_.load(std::memory_order_acquire);
    if (expected == static_cast<std::uint32_t>(AudioSessionStateV1::Starting) ||
        expected == static_cast<std::uint32_t>(AudioSessionStateV1::Running)) {
        (void)session_.compare_exchange_strong(expected,
            static_cast<std::uint32_t>(AudioSessionStateV1::Recovering),
            std::memory_order_acq_rel, std::memory_order_acquire);
    }
}

bool AudioControlV1::Push(Command command) noexcept {
    if (StopRequested()) return false;
    const auto write = write_.load(std::memory_order_relaxed);
    const auto next = Next(write);
    if (next == read_.load(std::memory_order_acquire)) return false;
    commands_[write] = command;
    write_.store(next, std::memory_order_release);
    return true;
}
bool AudioControlV1::TryStart(std::uint32_t id, ValidatedPcmClipV1 clip, VoiceParamsV1 params) noexcept {
    return id < kMaxVoicesV1 && clip && IsValidVoiceParamsV1(params) && Push({Kind::Start,id,clip,params});
}
bool AudioControlV1::TrySetParams(std::uint32_t id, VoiceParamsV1 params) noexcept {
    return id < kMaxVoicesV1 && IsValidVoiceParamsV1(params) && Push({Kind::Params,id,{},params});
}
bool AudioControlV1::TryStop(std::uint32_t id) noexcept {
    return id < kMaxVoicesV1 && Push({Kind::Stop,id,{},{}});
}
bool AudioControlV1::TryRelease(std::uint32_t id) noexcept {
    return id < kMaxVoicesV1 && Push({Kind::Release,id,{},{}});
}
bool AudioControlV1::TryStopAll() noexcept {
    return Push({});
}
bool AudioControlV1::TrySetRoomReverb(RoomReverbParamsV1 params) noexcept {
    if(!IsValidRoomReverbParamsV1(params)) return false;
    Command cmd;cmd.kind=Kind::RoomReverb;cmd.room=params;return Push(cmd);
}
bool AudioControlV1::TrySetOutputGain(OutputGainParamsV1 params) noexcept {
    if (!IsValidOutputGainParamsV1(params)) return false;
    Command cmd; cmd.kind=Kind::OutputGain; cmd.output=params; return Push(cmd);
}

bool AudioControlV1::TrySetOutputMuted(bool muted, std::uint32_t unmuteMilliseconds) noexcept {
    if (StopRequested() || unmuteMilliseconds > kMaxTransitionMillisecondsV1) return false;
    muteIntent_.store(muted?kMuteIntent:unmuteMilliseconds,std::memory_order_release);
    return true;
}

AudioControlReceiptV1 AudioControlV1::ApplyPending(MixerV1& mixer) noexcept {
    AudioControlReceiptV1 result;
    auto read = read_.load(std::memory_order_relaxed);
    const auto end = write_.load(std::memory_order_acquire);
    for (std::uint32_t n=0; n<kAudioControlBatchV1 && read!=end && !StopRequested(); ++n) {
        const auto cmd = commands_[read]; // copy before freeing producer slot
        read = Next(read);
        read_.store(read,std::memory_order_release);
        bool applied = false;
        switch (cmd.kind) {
            case Kind::Start: {
                auto& handle = voiceIds_[cmd.id];
                applied = !mixer.IsActive(handle) && mixer.StartValidated(cmd.clip, cmd.params, handle);
                break;
            }
            case Kind::Params:
                applied = mixer.SetParams(voiceIds_[cmd.id],cmd.params);
                break;
            case Kind::Stop:
                applied = mixer.Stop(voiceIds_[cmd.id]);
                if (applied) voiceIds_[cmd.id] = {};
                break;
            case Kind::Release:
                applied = mixer.Release(voiceIds_[cmd.id]);
                break;
            case Kind::RoomReverb:
                applied=mixer.SetRoomReverb(cmd.room);
                break;
            case Kind::OutputGain:
                applied=mixer.SetOutputGain(cmd.output);
                break;
            case Kind::StopAll:
                mixer.StopAll();
                voiceIds_.fill({});
                applied = true;
                break;
        }
        if (applied) ++result.applied; else ++result.rejected;
    }
    // Apply the newest mute request after FIFO gain updates, before mixing.
    // Never let a full voice-command queue delay an accepted mute intent.
    if (!StopRequested()) {
        const auto intent=muteIntent_.load(std::memory_order_acquire);
        if (intent!=kNoMuteIntent && intent!=appliedMuteIntent_) {
            if (mixer.SetOutputMuted((intent&kMuteIntent)!=0,intent&~kMuteIntent)) {
                appliedMuteIntent_=intent;
                ++result.applied;
            } else {
                // Consume an invalid/unprepared request once; no repeated rejection.
                appliedMuteIntent_=intent;
                ++result.rejected;
            }
        }
    }
    return result;
}
} // namespace black::echo
