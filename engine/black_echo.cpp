#include "black_echo.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace black::echo {

bool IsValidReflectionTapV1(ReflectionTapV1 t) noexcept {
    return std::isfinite(t.delaySeconds)&&t.delaySeconds>=0&&t.delaySeconds<=kMaxReflectionDelaySecondsV1&&
        std::isfinite(t.leftGain)&&t.leftGain>=0&&t.leftGain<=kMaxVoiceGainV1&&
        std::isfinite(t.rightGain)&&t.rightGain>=0&&t.rightGain<=kMaxVoiceGainV1&&
        std::isfinite(t.highFrequencyGain)&&t.highFrequencyGain>=0&&t.highFrequencyGain<=1;
}

bool IsValidVoiceParamsV1(const VoiceParamsV1& params) noexcept {
    if(params.reflectionCount>kMaxReflectionTapsV1) return false;
    for(std::size_t i=0;i<params.reflectionCount;++i)
        if(!IsValidReflectionTapV1(params.reflections[i])) return false;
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
    if(output.empty()||source.empty()) return false;
    const std::less<const float*> less;
    return less(output.data(), source.data() + source.size()) &&
           less(source.data(), output.data() + output.size());
}

} // namespace

bool MixerV1::Prepare(std::uint32_t sampleRate, std::uint32_t maxVoices) noexcept {
    if (sampleRate < kMinSampleRateV1 || sampleRate > kMaxSampleRateV1 ||
        maxVoices == 0 || maxVoices > kMaxVoicesV1) return false;
    StopAll();
    reflectionStorage_={};reflectionStride_=0;
    sampleRate_ = sampleRate;
    capacity_ = maxVoices;
    // Matched exponential one-pole split, nominal 1 kHz cutoff. The dry
    // path remains exact when highFrequencyGain==1, with warm filter state.
    lowpassAlpha_ = -std::expm1(-6.2831853071795864769 * 1000.0 / double(sampleRate));
    return true;
}

std::size_t MixerV1::RequiredReflectionStorageFloats() const noexcept {
    return capacity_ ? std::size_t(capacity_)*((sampleRate_+3u)/4u+2u) : 0;
}
bool MixerV1::PrepareReflections(std::span<float> storage) noexcept {
    if(capacity_==0||activeVoiceCount_!=0) return false;
    if(storage.empty()) {reflectionStorage_={};reflectionStride_=0;return true;}
    const auto required=RequiredReflectionStorageFloats();
    if(storage.size()<required) return false;
    reflectionStride_=(sampleRate_+3u)/4u+2u;
    reflectionStorage_=storage.first(required);
    // Per-slot historyWritten prevents stale reads, so no clearing is needed.
    return true;
}

void MixerV1::ApplyReflections(Voice& voice,const VoiceParamsV1& params,bool immediate) noexcept {
    const std::size_t count=params.reflectionCount;
    if(immediate||params.transitionMilliseconds==0) {
        for(std::size_t i=0;i<count;++i) {
            const auto& t=params.reflections[i];auto& r=voice.taps[i];
            if(immediate||i>=voice.tapSlots) r={};
            r.frames=r.targetFrames=t.delaySeconds*sampleRate_;
            r.left=r.targetLeft=t.leftGain;r.right=r.targetRight=t.rightGain;
            r.high=r.targetHigh=t.highFrequencyGain;
        }
        for(std::size_t i=count;i<voice.tapSlots;++i) voice.taps[i]={};
        voice.tapSlots=voice.targetSlots=count;voice.tapRampRemaining=0;
        return;
    }
    bool unchanged=count==voice.targetSlots;
    for(std::size_t i=0;i<count&&unchanged;++i) {
        const auto& t=params.reflections[i];const auto& r=voice.taps[i];
        unchanged=t.delaySeconds*sampleRate_==r.targetFrames&&t.leftGain==r.targetLeft&&
                  t.rightGain==r.targetRight&&t.highFrequencyGain==r.targetHigh;
    }
    if(unchanged) return;
    for(std::size_t i=0;i<count;++i) {
        const auto& t=params.reflections[i];auto& r=voice.taps[i];
        if(i>=voice.tapSlots) {
            r={};r.frames=t.delaySeconds*sampleRate_;r.high=t.highFrequencyGain;
        }
        r.targetFrames=t.delaySeconds*sampleRate_;r.targetLeft=t.leftGain;
        r.targetRight=t.rightGain;r.targetHigh=t.highFrequencyGain;
    }
    for(std::size_t i=count;i<voice.tapSlots;++i) {
        auto& r=voice.taps[i];r.targetFrames=r.frames;r.targetHigh=r.high;
        r.targetLeft=r.targetRight=0;
    }
    voice.tapSlots=std::max(voice.tapSlots,count);voice.targetSlots=count;
    voice.tapRampRemaining=(sampleRate_*params.transitionMilliseconds+999u)/1000u;
}

void MixerV1::MixReflections(Voice& voice,std::uint32_t slot,float mono,double& left,double& right) noexcept {
    if(reflectionStorage_.empty()) return;
    auto history=reflectionStorage_.subspan(std::size_t(slot)*reflectionStride_,reflectionStride_);
    history[voice.historyWrite]=mono;
    voice.historyWritten=std::min(voice.historyWritten+1,reflectionStride_);
    const bool ramp=voice.tapRampRemaining!=0;
    for(std::size_t i=0;i<voice.tapSlots;++i) {
        auto& t=voice.taps[i];
        if(ramp) {
            const double n=voice.tapRampRemaining;
            t.frames+=(t.targetFrames-t.frames)/n;
            t.left+=(t.targetLeft-t.left)/n;t.right+=(t.targetRight-t.right)/n;
            t.high+=(t.targetHigh-t.high)/n;
            if(voice.tapRampRemaining==1) {
                t.frames=t.targetFrames;t.left=t.targetLeft;t.right=t.targetRight;t.high=t.targetHigh;
            }
        }
        const auto whole=static_cast<std::size_t>(t.frames);
        const double frac=t.frames-double(whole);
        const std::size_t at=(voice.historyWrite+reflectionStride_-whole)%reflectionStride_;
        double sample=whole<voice.historyWritten ? history[at] : 0;
        if(frac!=0) {
            const auto older=at==0 ? reflectionStride_-1 : at-1;
            const double old=whole+1<voice.historyWritten ? history[older] : 0;
            sample+=(old-sample)*frac;
        }
        t.low+=lowpassAlpha_*(sample-t.low);
        if(t.high!=1) sample=t.low+t.high*(sample-t.low);
        left+=sample*t.left;right+=sample*t.right;
    }
    if(ramp&&--voice.tapRampRemaining==0) {
        for(std::size_t i=voice.targetSlots;i<voice.tapSlots;++i) voice.taps[i]={};
        voice.tapSlots=voice.targetSlots;
    }
    if(++voice.historyWrite==reflectionStride_) voice.historyWrite=0;
}

void MixerV1::BeginTail(Voice& voice) noexcept {
    double maxDelay=0;
    bool audible=false;
    for(std::size_t i=0;i<voice.tapSlots;++i) {
        const auto& t=voice.taps[i];
        if(t.left>0||t.right>0||t.targetLeft>0||t.targetRight>0) {
            audible=true;maxDelay=std::max({maxDelay,t.frames,t.targetFrames});
        }
    }
    if(!audible||voice.historyWritten==0) {Deactivate(voice);return;}
    voice.draining=true;
    // 20 ms nominal one-pole decay guard (well beyond its time constant).
    voice.tailFramesRemaining=static_cast<std::uint32_t>(std::ceil(maxDelay))+
        (sampleRate_*20u+999u)/1000u+1u;
}

void MixerV1::ApplyParams(Voice& voice, const VoiceParamsV1& params, bool immediate) noexcept {
    ApplyReflections(voice,params,immediate);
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
    voice.historyWrite=voice.historyWritten=0;
    voice.tapSlots=voice.targetSlots=voice.tapRampRemaining=voice.tailFramesRemaining=0;
    voice.draining=false;
    ++voice.generation;
    ApplyParams(voice, params, true);
    voice.active = true;
    ++activeVoiceCount_;
    handle = {slot, voice.generation};
}

bool MixerV1::Start(PcmClipViewV1 clip, VoiceParamsV1 params,
                    VoiceHandleV1& handle) noexcept {
    if (capacity_ == 0 || clip.sampleRate != sampleRate_ || !IsValidVoiceParamsV1(params)||
        (params.reflectionCount!=0&&reflectionStorage_.empty())||
        Overlaps(reflectionStorage_,clip.samples)) return false;
    const auto slot = FindFreeSlot();
    if (slot == capacity_) return false;
    ValidatedPcmClipV1 validated;
    if (!ValidatePcmClipV1(clip, validated)) return false;
    PublishVoice(slot, validated, params, handle);
    return true;
}

bool MixerV1::StartValidated(ValidatedPcmClipV1 clip, VoiceParamsV1 params,
                             VoiceHandleV1& handle) noexcept {
    if (capacity_ == 0 || !clip || clip.SampleRate() != sampleRate_ || !IsValidVoiceParamsV1(params)||
        (params.reflectionCount!=0&&reflectionStorage_.empty())||
        Overlaps(reflectionStorage_,clip.view_.samples)) return false;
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
    if (!IsActive(handle) || !IsValidVoiceParamsV1(params)||voices_[handle.slot].draining||
        (params.reflectionCount!=0&&reflectionStorage_.empty())) return false;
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

bool MixerV1::Release(VoiceHandleV1 handle) noexcept {
    if(!IsActive(handle)||voices_[handle.slot].draining) return false;
    BeginTail(voices_[handle.slot]);
    return true;
}

void MixerV1::StopAll() noexcept {
    for (Voice& voice : voices_) Deactivate(voice);
}

bool MixerV1::Render(std::span<float> output) noexcept {
    if (capacity_ == 0 || output.size() % 2 != 0 ||
        output.size() / 2 > kMaxBlockFramesV1) return false;
    if (output.empty()) return true;
    if(Overlaps(output,reflectionStorage_)) return false;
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
            if(voice.draining) {
                MixReflections(voice,slot,0,left,right);
                if(--voice.tailFramesRemaining==0) Deactivate(voice);
                continue;
            }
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
            // Reflections use the emitted signal before direct gain/filter.
            // Stereo emission is downmixed only for the mono reflection history.
            MixReflections(voice,slot,static_cast<float>(.5*(a+b)),left,right);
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
                } else BeginTail(voice);
            }
        }
        output[frame * 2] = static_cast<float>(std::clamp(left, -1.0, 1.0));
        output[frame * 2 + 1] = static_cast<float>(std::clamp(right, -1.0, 1.0));
    }
    return true;
}

} // namespace black::echo
