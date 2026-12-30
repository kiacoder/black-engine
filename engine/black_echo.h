#pragma once

// Black Echo: device-independent, portable CPU audio mixer foundation.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace black::echo {

inline constexpr std::uint32_t kMinSampleRateV1 = 8'000;
inline constexpr std::uint32_t kMaxSampleRateV1 = 192'000;
inline constexpr std::uint32_t kMaxVoicesV1 = 64;
inline constexpr std::size_t kMaxBlockFramesV1 = 4'096;
inline constexpr std::size_t kMaxClipFramesV1 = 16'777'216;
inline constexpr float kMaxVoiceGainV1 = 4.0f;
inline constexpr float kMinPlaybackRateV1 = 0.25f;
inline constexpr float kMaxPlaybackRateV1 = 4.0f;
inline constexpr std::uint32_t kMaxTransitionMillisecondsV1 = 1000;

enum class PcmChannelsV1 : std::uint8_t { Mono = 1, Stereo = 2 };

// Normalized, interleaved float PCM. Mono duplicates to both output channels.
// The clip must have the prepared sample rate: V1 does not resample.
// The caller owns storage; it must remain alive and immutable throughout any
// active voice that uses it. No sample ownership or allocation occurs here.
struct PcmClipViewV1 {
    std::span<const float> samples{};
    std::uint32_t sampleRate = 0;
    PcmChannelsV1 channels = PcmChannelsV1::Mono;
};

// Producer-side validation token. The underlying caller-owned PCM must
// remain alive and immutable from validation until all uses have finished.
class ValidatedPcmClipV1 {
public:
    [[nodiscard]] explicit operator bool() const noexcept { return !view_.samples.empty(); }
    [[nodiscard]] std::uint32_t SampleRate() const noexcept { return view_.sampleRate; }
private:
    PcmClipViewV1 view_{};
    std::size_t frames_ = 0;
    friend bool ValidatePcmClipV1(PcmClipViewV1, ValidatedPcmClipV1&) noexcept;
    friend class MixerV1;
};
[[nodiscard]] bool ValidatePcmClipV1(PcmClipViewV1 clip, ValidatedPcmClipV1& output) noexcept;

// Shared first-reflection tap contract: amplitude gains per output channel,
// delay relative to direct arrival, with optional high-band attenuation.
inline constexpr std::size_t kMaxReflectionTapsV1=8;
inline constexpr double kMaxReflectionDelaySecondsV1=0.25;
struct ReflectionTapV1 {
    double delaySeconds=0;
    float leftGain=0,rightGain=0;
    float highFrequencyGain=1;
};
[[nodiscard]] bool IsValidReflectionTapV1(ReflectionTapV1 tap) noexcept;

// Algorithmic late-room reference; not a measured room impulse response.
inline constexpr float kMinRoomDecaySecondsV1=.1f;
inline constexpr float kMaxRoomDecaySecondsV1=8.f;
struct RoomReverbParamsV1 {
    float wetGain=0; // [0,1], default exact dry
    float decaySeconds=1.2f; // nominal low-band T60; [0.1,8]
    float highFrequencyGain=.6f; // feedback high-band gain, [0,1]
    std::uint32_t transitionMilliseconds=0;
};
[[nodiscard]] bool IsValidRoomReverbParamsV1(RoomReverbParamsV1 params) noexcept;

// Four-delay orthogonal feedback network. Caller-owned exclusive history;
// prepare/reset and coefficient calculation are control operations. Process
// produces wet-only stereo; no allocations/locks and no device dependencies.
class RoomReverbV1 final {
public:
    RoomReverbV1() noexcept=default;
    RoomReverbV1(const RoomReverbV1&)=delete;
    RoomReverbV1& operator=(const RoomReverbV1&)=delete;
    [[nodiscard]] static std::size_t RequiredStorageFloats(std::uint32_t rate) noexcept;
    [[nodiscard]] bool Prepare(std::uint32_t rate,std::span<float> storage) noexcept;
    [[nodiscard]] bool SetParams(RoomReverbParamsV1 params) noexcept;
    [[nodiscard]] bool Process(std::span<const float> mono,std::span<float> wetStereo) noexcept;
    [[nodiscard]] bool Prepared() const noexcept {return !storage_.empty();}
    [[nodiscard]] bool TailActive() const noexcept {return tailFrames_!=0;}
    void ResetHistory() noexcept;
private:
    struct Line {
        std::size_t offset=0,length=0,write=0,written=0;
        double low=0,gain=0,targetGain=0;
    };
    void Detach() noexcept;
    void MixSample(double mono,double& left,double& right) noexcept;
    [[nodiscard]] bool NeedsProcessing() const noexcept {return TailActive()||rampRemaining_!=0;}
    std::span<float> storage_{};
    std::array<Line,4> lines_{};
    std::uint32_t rate_=0,rampRemaining_=0,tailFrames_=0,tailBound_=0;
    double wet_=0,targetWet_=0,high_=1,targetHigh_=1,decay_=1.2,targetDecay_=1.2,alpha_=0;
    friend class MixerV1;
};

enum class PanLawV1 : std::uint8_t { LinearBalance, EqualPower };
struct VoiceParamsV1 {
    float gain = 1.0f; // [0, kMaxVoiceGainV1]
    float pan = 0.0f;  // [-1, +1]
    bool loop = false; // entire clip
    // Legacy default preserves each channel's gain at center. EqualPower
    // conserves summed squared mono gains (no HRTF or stereo downmix).
    PanLawV1 panLaw = PanLawV1::LinearBalance;
    float playbackRate = 1.0f; // source frames per output frame
    std::uint32_t transitionMilliseconds = 0; // SetParams only; zero preserves immediate updates
    float highFrequencyGain = 1.0f; // [0,1], relative high-band gain, 1 bypasses exactly
    std::uint32_t reflectionCount=0;
    std::array<ReflectionTapV1,kMaxReflectionTapsV1> reflections{};
    float reverbSend=0; // [0,1], post-direct gain/filter mono room bus
};
[[nodiscard]] bool IsValidVoiceParamsV1(const VoiceParamsV1& params) noexcept;

// Engine master output gain applied after direct/wet summation, before final
// hard clipping. This is a linear PCM control, not a loudness or hearing
// safety guarantee and not the OS/device volume.
struct OutputGainParamsV1 {
    float gain = 1.0f; // [0,1]
    std::uint32_t transitionMilliseconds = 0;
};
[[nodiscard]] bool IsValidOutputGainParamsV1(OutputGainParamsV1 params) noexcept;

// Handles belong to the issuing mixer. Finished/stopped/prepared-away handles
// cannot refer to a subsequently started voice in the same slot.
struct VoiceHandleV1 {
    std::uint32_t slot = kMaxVoicesV1;
    std::uint64_t generation = 0;
    friend bool operator==(const VoiceHandleV1&, const VoiceHandleV1&) = default;
};

// A single owner must serialize ALL calls, including queries and Render. In a
// device integration, control operations must run between renders or be passed
// to the owner by an external command mechanism. This mixer has no internal
// locks and is not a concurrent control queue or a device backend.
class MixerV1 final {
public:
    MixerV1() noexcept = default;
    MixerV1(const MixerV1&) = delete;
    MixerV1& operator=(const MixerV1&) = delete;
    MixerV1(MixerV1&&) = delete;
    MixerV1& operator=(MixerV1&&) = delete;

    // Fixed storage is provisioned in the object; Prepare selects a bounded
    // sample rate and capacity and stops all old voices. Invalid requests leave
    // the current state intact. Call before rendering, outside the audio block.
    [[nodiscard]] bool Prepare(std::uint32_t sampleRate, std::uint32_t maxVoices) noexcept;
    [[nodiscard]] std::uint32_t SampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] std::uint32_t Capacity() const noexcept { return capacity_; }
    // Optional caller-owned, exclusive writable mono history, bound only
    // while no voices are active. Prepare detaches it. Empty disables it.
    [[nodiscard]] std::size_t RequiredReflectionStorageFloats() const noexcept;
    [[nodiscard]] bool PrepareReflections(std::span<float> storage) noexcept;
    [[nodiscard]] std::size_t RequiredRoomReverbStorageFloats() const noexcept {
        return RoomReverbV1::RequiredStorageFloats(sampleRate_);
    }
    // Exclusive bank, bind while no voices active; empty detaches and drops tail.
    [[nodiscard]] bool PrepareRoomReverb(std::span<float> storage) noexcept;
    [[nodiscard]] bool SetRoomReverb(RoomReverbParamsV1 params) noexcept {return room_.SetParams(params);}
    [[nodiscard]] bool RoomReverbTailActive() const noexcept {return room_.TailActive();}
    [[nodiscard]] std::uint32_t ActiveVoiceCount() const noexcept { return activeVoiceCount_; }

    // Owner only, between renders. Mute is exact zero at the next mixed
    // frame, including reflections and reverb; playback and wet history
    // still advance. Unmute starts from zero and uses the requested transition.
    // Gain edits while muted change the stored unmute target, not output.
    // Prepare resets to legacy unity/unmuted; StopAll preserves output policy.
    [[nodiscard]] bool SetOutputGain(OutputGainParamsV1 params) noexcept;
    [[nodiscard]] bool SetOutputMuted(bool muted, std::uint32_t unmuteMilliseconds=0) noexcept;
    [[nodiscard]] bool OutputMuted() const noexcept { return outputMuted_; }
    [[nodiscard]] float TargetOutputGain() const noexcept { return static_cast<float>(targetOutputGain_); }

    // Validates format, bounds and every sample (finite normalized [-1,1]).
    // Start is a control operation, not a render-time clip validation step.
    // On failure neither the mixer nor the caller's handle changes.
    [[nodiscard]] bool Start(PcmClipViewV1 clip, VoiceParamsV1 params,
                             VoiceHandleV1& handle) noexcept;
    // Already validated immutable PCM: no traversal of clip samples here.
    [[nodiscard]] bool StartValidated(ValidatedPcmClipV1 clip, VoiceParamsV1 params,
                                      VoiceHandleV1& handle) noexcept;
    [[nodiscard]] bool IsActive(VoiceHandleV1 handle) const noexcept;
    [[nodiscard]] bool SetParams(VoiceHandleV1 handle, VoiceParamsV1 params) noexcept;
    [[nodiscard]] bool Stop(VoiceHandleV1 handle) noexcept; // immediate, drops tail
    // End dry playback now; drain already emitted reflection history.
    [[nodiscard]] bool Release(VoiceHandleV1 handle) noexcept;
    void StopAll() noexcept;

    // Overwrites interleaved stereo float PCM, at most kMaxBlockFramesV1.
    // Mixes slots in ascending order into double accumulators, hard clips
    // once to [-1,1] and writes silence where no voices remain. Empty output
    // is a no-op on a prepared mixer. Invalid block size, unprepared mixer,
    // or output overlapping an active source clip fail without modifying
    // output or advancing ANY voice. Render allocates nothing and takes no
    // locks. Optional linear gain/rate transitions and fractional sample
    // interpolation, first-order high-band attenuation and optional live wet taps;
    // optional late-room wet bus; no device I/O or sample-rate conversion.
    [[nodiscard]] bool Render(std::span<float> stereoOutput) noexcept;

private:
    struct LiveTap {
        double frames=0,left=0,right=0,high=1,low=0;
        double targetFrames=0,targetLeft=0,targetRight=0,targetHigh=1;
    };
    struct Voice {
        PcmClipViewV1 clip{};
        double phase = 0;
        std::size_t frameCount = 0;
        std::uint64_t generation = 0;
        double leftGain = 1.0;
        double rightGain = 1.0;
        double rate = 1.0;
        double targetLeft = 1.0;
        double targetRight = 1.0;
        double targetRate = 1.0;
        double highGain = 1.0;
        double targetHigh = 1.0;
        double roomSend=0,targetRoomSend=0;
        double lowLeft = 0.0;
        double lowRight = 0.0;
        std::uint32_t rampRemaining = 0;
        std::array<LiveTap,kMaxReflectionTapsV1> taps{};
        std::size_t tapSlots=0,targetSlots=0,historyWrite=0,historyWritten=0;
        std::uint32_t tapRampRemaining=0,tailFramesRemaining=0;
        bool draining=false;
        bool loop = false;
        bool active = false;
    };
    void ApplyParams(Voice& voice, const VoiceParamsV1& params, bool immediate) noexcept;
    void ApplyReflections(Voice& voice, const VoiceParamsV1& params, bool immediate) noexcept;
    void MixReflections(Voice& voice,std::uint32_t slot,float mono,double& left,double& right) noexcept;
    void BeginTail(Voice& voice) noexcept;
    [[nodiscard]] std::uint32_t FindFreeSlot() const noexcept;
    void PublishVoice(std::uint32_t slot, ValidatedPcmClipV1 clip, VoiceParamsV1 params,
                      VoiceHandleV1& handle) noexcept;
    void Deactivate(Voice& voice) noexcept;
    void BeginOutputGainTransition(std::uint32_t milliseconds) noexcept;
    void AdvanceOutputGain() noexcept;

    std::array<Voice, kMaxVoicesV1> voices_{};
    std::uint32_t sampleRate_ = 0;
    std::uint32_t capacity_ = 0;
    std::uint32_t activeVoiceCount_ = 0;
    double lowpassAlpha_ = 0.0;
    double outputGain_ = 1.0, targetOutputGain_ = 1.0;
    std::uint32_t outputRampRemaining_ = 0;
    bool outputMuted_ = false;
    std::span<float> reflectionStorage_{};
    std::size_t reflectionStride_=0;
    RoomReverbV1 room_{};
};

} // namespace black::echo
