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
           (params.panLaw == PanLawV1::LinearBalance || params.panLaw == PanLawV1::EqualPower) &&
           std::isfinite(params.playbackRate) && params.playbackRate >= kMinPlaybackRateV1 &&
           params.playbackRate <= kMaxPlaybackRateV1 &&
           params.transitionMilliseconds <= kMaxTransitionMillisecondsV1 &&
           std::isfinite(params.highFrequencyGain) &&
           params.highFrequencyGain >= 0.0f && params.highFrequencyGain <= 1.0f;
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
    // Matched exponential one-pole split, nominal 1 kHz cutoff. The dry
    // path remains exact when highFrequencyGain==1, with warm filter state.
    lowpassAlpha_ = -std::expm1(-6.2831853071795864769 * 1000.0 / double(sampleRate));
    return true;
}

void MixerV1::ApplyParams(Voice& voice, VoiceParamsV1 params, bool immediate) noexcept {
    float left, right;
    if (params.panLaw == PanLawV1::EqualPower) {
        left = params.gain * std::sqrt(0.5f * (1.0f - params.pan));
        right = params.gain * std::sqrt(0.5f * (1.0f + params.pan));
    } else {
        left = params.gain * (params.pan > 0.0f ? 1.0f - params.pan : 1.0f);
        right = params.gain * (params.pan < 0.0f ? 1.0f + params.pan : 1.0f);
    }
    voice.loop = params.loop;
    if (immediate || params.transitionMilliseconds == 0) {
        voice.leftGain = voice.targetLeft = left;
        voice.rightGain = voice.targetRight = right;
        voice.rate = voice.targetRate = params.playbackRate;
        voice.highGain = voice.targetHigh = params.highFrequencyGain;
        voice.rampRemaining = 0;
        return;
    }
    // Repeated identical game updates do not restart an in-flight transition.
    if (voice.targetLeft == left && voice.targetRight == right &&
        voice.targetRate == params.playbackRate && voice.targetHigh == params.highFrequencyGain) return;
    voice.targetLeft = left;
    voice.targetRight = right;
    voice.targetRate = params.playbackRate;
    voice.targetHigh = params.highFrequencyGain;
    voice.rampRemaining = (sampleRate_ * params.transitionMilliseconds + 999u) / 1000u;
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
    voice.phase = 0;
    voice.frameCount = clip.frames_;
    voice.lowLeft = voice.lowRight = 0.0;
    ++voice.generation;
    ApplyParams(voice, params, true);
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
    ApplyParams(voices_[handle.slot], params, false);
    return true;
}

void MixerV1::Deactivate(Voice& voice) noexcept {
    if (!voice.active) return;
    voice.active = false;
    voice.clip = {};
    voice.phase = 0;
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
            if (voice.rampRemaining != 0) {
                const double remaining = voice.rampRemaining;
                voice.leftGain += (voice.targetLeft - voice.leftGain) / remaining;
                voice.rightGain += (voice.targetRight - voice.rightGain) / remaining;
                voice.rate += (voice.targetRate - voice.rate) / remaining;
                voice.highGain += (voice.targetHigh - voice.highGain) / remaining;
                if (--voice.rampRemaining == 0) {
                    voice.leftGain = voice.targetLeft;
                    voice.rightGain = voice.targetRight;
                    voice.rate = voice.targetRate;
                    voice.highGain = voice.targetHigh;
                }
            }
            const bool stereo = voice.clip.channels == PcmChannelsV1::Stereo;
            const std::size_t stride = stereo ? 2 : 1;
            const auto sourceFrame = static_cast<std::size_t>(voice.phase);
            const auto index = sourceFrame * stride;
            const double fraction = voice.phase - static_cast<double>(sourceFrame);
            double a = voice.clip.samples[index], b = voice.clip.samples[index + (stereo ? 1 : 0)];
            // Preserve the exact old arithmetic for integer phase, including 1x.
            if (fraction != 0.0) {
                const auto nextFrame = sourceFrame + 1 < voice.frameCount ? sourceFrame + 1 :
                                       (voice.loop ? 0 : sourceFrame);
                const auto next = nextFrame * stride;
                a += (double(voice.clip.samples[next]) - a) * fraction;
                b += (double(voice.clip.samples[next + (stereo ? 1 : 0)]) - b) * fraction;
            }
            // Warm state even in the exact bypass case so switching on the
            // shelf never reads stale samples from an earlier voice.
            voice.lowLeft += lowpassAlpha_ * (a - voice.lowLeft);
            voice.lowRight += lowpassAlpha_ * (b - voice.lowRight);
            if (voice.highGain != 1.0) {
                a = voice.lowLeft + voice.highGain * (a - voice.lowLeft);
                b = voice.lowRight + voice.highGain * (b - voice.lowRight);
            }
            left += a * voice.leftGain;
            right += b * voice.rightGain;
            voice.phase += voice.rate;
            const double end = static_cast<double>(voice.frameCount);
            if (voice.phase >= end) {
                if (voice.loop) {
                    // Common case avoids fmod; short clips can cross many seams.
                    voice.phase -= end;
                    if (voice.phase >= end) voice.phase = std::fmod(voice.phase, end);
                } else Deactivate(voice);
            }
        }
        output[frame * 2] = static_cast<float>(std::clamp(left, -1.0, 1.0));
        output[frame * 2 + 1] = static_cast<float>(std::clamp(right, -1.0, 1.0));
    }
    return true;
}

} // namespace black::echo
