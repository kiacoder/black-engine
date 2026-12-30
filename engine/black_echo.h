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
};
[[nodiscard]] bool IsValidVoiceParamsV1(VoiceParamsV1 params) noexcept;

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
    [[nodiscard]] std::uint32_t ActiveVoiceCount() const noexcept { return activeVoiceCount_; }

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
    [[nodiscard]] bool Stop(VoiceHandleV1 handle) noexcept;
    void StopAll() noexcept;

    // Overwrites interleaved stereo float PCM, at most kMaxBlockFramesV1.
    // Mixes slots in ascending order into double accumulators, hard clips
    // once to [-1,1] and writes silence where no voices remain. Empty output
    // is a no-op on a prepared mixer. Invalid block size, unprepared mixer,
    // or output overlapping an active source clip fail without modifying
    // output or advancing ANY voice. Render allocates nothing and takes no
    // locks. Optional linear gain/rate transitions and fractional sample
    // interpolation and a first-order high-band attenuation reference;
    // no device I/O, sample-rate conversion, or room reverberation.
    [[nodiscard]] bool Render(std::span<float> stereoOutput) noexcept;

private:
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
        double lowLeft = 0.0;
        double lowRight = 0.0;
        std::uint32_t rampRemaining = 0;
        bool loop = false;
        bool active = false;
    };
    void ApplyParams(Voice& voice, VoiceParamsV1 params, bool immediate) noexcept;
    [[nodiscard]] std::uint32_t FindFreeSlot() const noexcept;
    void PublishVoice(std::uint32_t slot, ValidatedPcmClipV1 clip, VoiceParamsV1 params,
                      VoiceHandleV1& handle) noexcept;
    void Deactivate(Voice& voice) noexcept;

    std::array<Voice, kMaxVoicesV1> voices_{};
    std::uint32_t sampleRate_ = 0;
    std::uint32_t capacity_ = 0;
    std::uint32_t activeVoiceCount_ = 0;
    double lowpassAlpha_ = 0.0;
};

} // namespace black::echo
