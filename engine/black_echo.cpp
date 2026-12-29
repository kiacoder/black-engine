#include "black_echo.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace black::echo {

bool IsValidVoiceParamsV1(VoiceParamsV1 params) noexcept {
    return std::isfinite(params.gain) && params.gain >= 0.0f &&
           params.gain <= kMaxVoiceGainV1 && std::isfinite(params.pan) &&
           params.pan >= -1.0f && params.pan <= 1.0f &&
           (params.panLaw == PanLawV1::LinearBalance || params.panLaw == PanLawV1::EqualPower);
}

namespace {
std::size_t ChannelCount(PcmChannelsV1 channels) noexcept {
    switch (channels) {
        case PcmChannelsV1::Mono: return 1;
        case PcmChannelsV1::Stereo: return 2;
    }
    return 0;
}

bool Overlaps(std::span<float> output, std::span<const float> source) noexcept {
    // std::less supplies a strict total ordering even for pointers into
    // distinct objects. No pointer subtraction between unrelated allocations.
    const std::less<const float*> less;
    return less(output.data(), source.data() + source.size()) &&
           less(source.data(), output.data() + output.size());
}

} // namespace

bool MixerV1::Prepare(std::uint32_t sampleRate, std::uint32_t maxVoices) noexcept {
    if (sampleRate < kMinSampleRateV1 || sampleRate > kMaxSampleRateV1 ||
        maxVoices == 0 || maxVoices > kMaxVoicesV1) return false;
    StopAll();
    sampleRate_ = sampleRate;
    capacity_ = maxVoices;
    return true;
}

void MixerV1::ApplyParams(Voice& voice, VoiceParamsV1 params) noexcept {
    if (params.panLaw == PanLawV1::EqualPower) {
        voice.leftGain = params.gain * std::sqrt(0.5f * (1.0f - params.pan));
        voice.rightGain = params.gain * std::sqrt(0.5f * (1.0f + params.pan));
    } else {
        voice.leftGain = params.gain * (params.pan > 0.0f ? 1.0f - params.pan : 1.0f);
        voice.rightGain = params.gain * (params.pan < 0.0f ? 1.0f + params.pan : 1.0f);
    }
    voice.loop = params.loop;
}

bool ValidatePcmClipV1(PcmClipViewV1 clip, ValidatedPcmClipV1& output) noexcept {
    const std::size_t channels = ChannelCount(clip.channels);
    if (clip.sampleRate < kMinSampleRateV1 || clip.sampleRate > kMaxSampleRateV1 ||
        channels == 0 || clip.samples.empty() || clip.samples.size() % channels != 0)
        return false;
    const std::size_t frames = clip.samples.size() / channels;
    if (frames > kMaxClipFramesV1) return false;
    for (const float sample : clip.samples)
        if (!std::isfinite(sample) || sample < -1.0f || sample > 1.0f) return false;
    output.view_ = clip;
    output.frames_ = frames;
    return true;
}

std::uint32_t MixerV1::FindFreeSlot() const noexcept {
    for (std::uint32_t slot = 0; slot < capacity_; ++slot) {
        const Voice& voice = voices_[slot];
        if (!voice.active && voice.generation != std::numeric_limits<std::uint64_t>::max()) return slot;
    }
    return capacity_;
}

void MixerV1::PublishVoice(std::uint32_t slot, ValidatedPcmClipV1 clip, VoiceParamsV1 params,
                           VoiceHandleV1& handle) noexcept {
    Voice& voice = voices_[slot];
    voice.clip = clip.view_;
    voice.frame = 0;
    voice.frameCount = clip.frames_;
    ++voice.generation;
    ApplyParams(voice, params);
    voice.active = true;
    ++activeVoiceCount_;
    handle = {slot, voice.generation};
}

bool MixerV1::Start(PcmClipViewV1 clip, VoiceParamsV1 params,
                    VoiceHandleV1& handle) noexcept {
    if (capacity_ == 0 || clip.sampleRate != sampleRate_ || !IsValidVoiceParamsV1(params)) return false;
    const auto slot = FindFreeSlot();
    if (slot == capacity_) return false;
    ValidatedPcmClipV1 validated;
    if (!ValidatePcmClipV1(clip, validated)) return false;
    PublishVoice(slot, validated, params, handle);
    return true;
}

bool MixerV1::StartValidated(ValidatedPcmClipV1 clip, VoiceParamsV1 params,
                             VoiceHandleV1& handle) noexcept {
    if (capacity_ == 0 || !clip || clip.SampleRate() != sampleRate_ || !IsValidVoiceParamsV1(params)) return false;
    const auto slot = FindFreeSlot();
    if (slot == capacity_) return false;
    PublishVoice(slot, clip, params, handle);
    return true;
}

bool MixerV1::IsActive(VoiceHandleV1 handle) const noexcept {
    return handle.slot < capacity_ && handle.generation != 0 &&
           voices_[handle.slot].active && voices_[handle.slot].generation == handle.generation;
}

bool MixerV1::SetParams(VoiceHandleV1 handle, VoiceParamsV1 params) noexcept {
    if (!IsActive(handle) || !IsValidVoiceParamsV1(params)) return false;
    ApplyParams(voices_[handle.slot], params);
    return true;
}

void MixerV1::Deactivate(Voice& voice) noexcept {
    if (!voice.active) return;
    voice.active = false;
    voice.clip = {};
    voice.frame = 0;
    voice.frameCount = 0;
    --activeVoiceCount_;
}

bool MixerV1::Stop(VoiceHandleV1 handle) noexcept {
    if (!IsActive(handle)) return false;
    Deactivate(voices_[handle.slot]);
    return true;
}

void MixerV1::StopAll() noexcept {
    for (Voice& voice : voices_) Deactivate(voice);
}

bool MixerV1::Render(std::span<float> output) noexcept {
    if (capacity_ == 0 || output.size() % 2 != 0 ||
        output.size() / 2 > kMaxBlockFramesV1) return false;
    if (output.empty()) return true;
    // Validate the entire destination against live clip storage before writing
    // any output or updating a cursor. In-place mixing into a clip is invalid.
    for (std::uint32_t slot = 0; slot < capacity_; ++slot) {
        const Voice& voice = voices_[slot];
        if (voice.active && Overlaps(output, voice.clip.samples)) return false;
    }
    if (activeVoiceCount_ == 0) {
        std::fill(output.begin(), output.end(), 0.0f);
        return true;
    }

    for (std::size_t frame = 0; frame < output.size() / 2; ++frame) {
        double left = 0.0;
        double right = 0.0;
        for (std::uint32_t slot = 0; slot < capacity_; ++slot) {
            Voice& voice = voices_[slot];
            if (!voice.active) continue;
            const bool stereo = voice.clip.channels == PcmChannelsV1::Stereo;
            const std::size_t index = voice.frame * (stereo ? 2 : 1);
            left += static_cast<double>(voice.clip.samples[index]) * voice.leftGain;
            right += static_cast<double>(voice.clip.samples[index + (stereo ? 1 : 0)]) * voice.rightGain;
            if (++voice.frame == voice.frameCount) {
                if (voice.loop) voice.frame = 0;
                else Deactivate(voice);
            }
        }
        output[frame * 2] = static_cast<float>(std::clamp(left, -1.0, 1.0));
        output[frame * 2 + 1] = static_cast<float>(std::clamp(right, -1.0, 1.0));
    }
    return true;
}

} // namespace black::echo
