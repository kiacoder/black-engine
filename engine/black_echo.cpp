#include "black_echo.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>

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
           params.highFrequencyGain >= 0.0f && params.highFrequencyGain <= 1.0f &&
           std::isfinite(params.reverbSend)&&params.reverbSend>=0&&params.reverbSend<=1;
}

bool IsValidOutputGainParamsV1(OutputGainParamsV1 params) noexcept {
    return std::isfinite(params.gain) && params.gain >= 0.0f &&
           params.gain <= 1.0f &&
           params.transitionMilliseconds <= kMaxTransitionMillisecondsV1;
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

bool IsValidRoomReverbParamsV1(RoomReverbParamsV1 p) noexcept {
    return std::isfinite(p.wetGain)&&p.wetGain>=0&&p.wetGain<=1&&
        std::isfinite(p.decaySeconds)&&p.decaySeconds>=kMinRoomDecaySecondsV1&&
        p.decaySeconds<=kMaxRoomDecaySecondsV1&&std::isfinite(p.highFrequencyGain)&&
        p.highFrequencyGain>=0&&p.highFrequencyGain<=1&&
        p.transitionMilliseconds<=kMaxTransitionMillisecondsV1;
}

namespace {
// Distinct odd delays, in tenths of milliseconds. Each delay is adjusted
// to be relatively prime to earlier lines to avoid shared short periods.
std::array<std::size_t,4> RoomLengths(std::uint32_t rate) noexcept {
    constexpr std::array<std::uint32_t,4> tenths{297,371,411,437};
    std::array<std::size_t,4> lengths{};
    for(std::size_t i=0;i<lengths.size();++i) {
        auto n=std::size_t((std::uint64_t(rate)*tenths[i]+9999u)/10000u)|1u;
        for(;;n+=2u) {
            bool coprime=true;
            for(std::size_t j=0;j<i;++j) coprime=coprime&&std::gcd(n,lengths[j])==1u;
            if(coprime) break;
        }
        lengths[i]=n;
    }
    return lengths;
}
std::uint32_t RoomTailBound(std::uint32_t rate,double decay,std::size_t longest) noexcept {
    return static_cast<std::uint32_t>(std::ceil(2.0*decay*rate))+static_cast<std::uint32_t>(longest);
}
} // namespace

std::size_t RoomReverbV1::RequiredStorageFloats(std::uint32_t rate) noexcept {
    if(rate<kMinSampleRateV1||rate>kMaxSampleRateV1) return 0;
    const auto lengths=RoomLengths(rate);
    return std::accumulate(lengths.begin(),lengths.end(),std::size_t{0});
}
bool RoomReverbV1::Prepare(std::uint32_t rate,std::span<float> storage) noexcept {
    const auto required=RequiredStorageFloats(rate);
    if(!required||storage.size()<required) return false;
    const auto lengths=RoomLengths(rate);
    Detach();
    rate_=rate;
    storage_=storage.first(required);
    std::size_t offset=0;
    for(std::size_t i=0;i<lines_.size();++i) {
        lines_[i].offset=offset;lines_[i].length=lengths[i];offset+=lengths[i];
    }
    alpha_=-std::expm1(-6.2831853071795864769*1200.0/double(rate));
    // Start from the documented default. Unwritten delay cells are never read.
    return SetParams({});
}
void RoomReverbV1::Detach() noexcept {
    storage_={};lines_={};rate_=rampRemaining_=tailFrames_=tailBound_=0;
    wet_=targetWet_=0;high_=targetHigh_=1;decay_=targetDecay_=1.2;alpha_=0;
}
void RoomReverbV1::ResetHistory() noexcept {
    for(auto& line:lines_) {line.write=line.written=0;line.low=0;}
    tailFrames_=0;
}
bool RoomReverbV1::SetParams(RoomReverbParamsV1 p) noexcept {
    if(!Prepared()||!IsValidRoomReverbParamsV1(p)) return false;
    const double newDecay=p.decaySeconds;
    if(p.transitionMilliseconds!=0&&targetWet_==p.wetGain&&
       targetHigh_==p.highFrequencyGain&&targetDecay_==newDecay) return true;
    std::size_t longest=0;
    for(auto& line:lines_) {
        // Field-amplitude decay by 60 dB after T60 seconds. Each diagonal
        // gain is strictly less than one; the following Hadamard is orthogonal.
        line.targetGain=std::exp(-6.9077552789821370521*double(line.length)/
                                 (double(rate_)*newDecay));
        longest=std::max(longest,line.length);
    }
    const auto newBound=RoomTailBound(rate_,newDecay,longest);
    if(TailActive()&&newDecay>std::max(decay_,targetDecay_))
        tailFrames_=std::max(tailFrames_,newBound);
    tailBound_=RoomTailBound(rate_,std::max(decay_,newDecay),longest);
    targetWet_=p.wetGain;targetHigh_=p.highFrequencyGain;targetDecay_=newDecay;
    rampRemaining_=(rate_*p.transitionMilliseconds+999u)/1000u;
    if(!rampRemaining_) {
        wet_=targetWet_;high_=targetHigh_;decay_=targetDecay_;
        for(auto& line:lines_) line.gain=line.targetGain;
        tailBound_=newBound;
    }
    return true;
}
void RoomReverbV1::MixSample(double mono,double& left,double& right) noexcept {
    if(!Prepared()) return;
    if(rampRemaining_) {
        const double n=rampRemaining_;
        wet_+=(targetWet_-wet_)/n;high_+=(targetHigh_-high_)/n;
        decay_+=(targetDecay_-decay_)/n;
        for(auto& line:lines_) line.gain+=(line.targetGain-line.gain)/n;
        if(--rampRemaining_==0) {
            wet_=targetWet_;high_=targetHigh_;decay_=targetDecay_;
            std::size_t longest=0;
            for(auto& line:lines_) {line.gain=line.targetGain;longest=std::max(longest,line.length);}
            tailBound_=RoomTailBound(rate_,decay_,longest);
        }
    }
    if(mono!=0) tailFrames_=std::max(tailFrames_,tailBound_);
    else if(!tailFrames_) return;
    std::array<double,4> d{},f{};
    for(std::size_t i=0;i<4;++i) {
        auto& line=lines_[i];
        d[i]=line.written==line.length ? storage_[line.offset+line.write] : 0;
        line.low+=alpha_*(d[i]-line.low);
        f[i]=line.gain*(line.low+high_*(d[i]-line.low));
    }
    // Orthonormal Hadamard feedback and orthonormal stereo readout.
    const std::array<double,4> mixed{
        .5*(f[0]+f[1]+f[2]+f[3]),.5*(f[0]-f[1]+f[2]-f[3]),
        .5*(f[0]+f[1]-f[2]-f[3]),.5*(f[0]-f[1]-f[2]+f[3])};
    left+=wet_*.5*(d[0]+d[1]-d[2]-d[3]);
    right+=wet_*.5*(d[0]-d[1]+d[2]-d[3]);
    for(std::size_t i=0;i<4;++i) {
        auto& line=lines_[i];
        const double value=.5*mono+mixed[i];
        storage_[line.offset+line.write]=std::abs(value)<1.e-15?0.f:static_cast<float>(value);
        if(++line.write==line.length) line.write=0;
        if(line.written<line.length) ++line.written;
    }
    if(mono==0&&--tailFrames_==0) ResetHistory();
}
bool RoomReverbV1::Process(std::span<const float> mono,std::span<float> output) noexcept {
    if(!Prepared()||mono.size()>kMaxBlockFramesV1||output.size()!=mono.size()*2||
       Overlaps(output,mono)||Overlaps(output,storage_)||
       Overlaps(storage_,mono)) return false;
    for(float sample:mono)
        if(!std::isfinite(sample)||sample<-1||sample>1) return false;
    for(std::size_t i=0;i<mono.size();++i) {
        double left=0,right=0;MixSample(mono[i],left,right);
        output[2*i]=static_cast<float>(std::clamp(left,-1.0,1.0));
        output[2*i+1]=static_cast<float>(std::clamp(right,-1.0,1.0));
    }
    return true;
}

bool MixerV1::Prepare(std::uint32_t sampleRate, std::uint32_t maxVoices) noexcept {
    if (sampleRate < kMinSampleRateV1 || sampleRate > kMaxSampleRateV1 ||
        maxVoices == 0 || maxVoices > kMaxVoicesV1) return false;
    StopAll();
    reflectionStorage_={};reflectionStride_=0;room_.Detach();
    sampleRate_ = sampleRate;
    capacity_ = maxVoices;
    outputMuted_ = false;
    outputGain_ = targetOutputGain_ = 1.0;
    outputRampRemaining_ = 0;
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
    if(storage.size()<required||Overlaps(storage.first(required),room_.storage_)) return false;
    reflectionStride_=(sampleRate_+3u)/4u+2u;
    reflectionStorage_=storage.first(required);
    // Per-slot historyWritten prevents stale reads, so no clearing is needed.
    return true;
}

bool MixerV1::PrepareRoomReverb(std::span<float> storage) noexcept {
    if(capacity_==0||activeVoiceCount_!=0) return false;
    if(storage.empty()) {room_.Detach();return true;}
    const auto required=RequiredRoomReverbStorageFloats();
    if(storage.size()<required||Overlaps(storage.first(required),reflectionStorage_)) return false;
    return room_.Prepare(sampleRate_,storage);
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
        voice.roomSend=voice.targetRoomSend=params.reverbSend;
        voice.rampRemaining = 0;
        return;
    }
    // Repeated identical game updates do not restart an in-flight transition.
    if (voice.targetLeft == left && voice.targetRight == right &&
        voice.targetRate == params.playbackRate && voice.targetHigh == params.highFrequencyGain &&
        voice.targetRoomSend==params.reverbSend) return;
    voice.targetLeft = left;
    voice.targetRight = right;
    voice.targetRate = params.playbackRate;
    voice.targetHigh = params.highFrequencyGain;
    voice.targetRoomSend=params.reverbSend;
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
        (params.reverbSend!=0&&!room_.Prepared())||
        Overlaps(reflectionStorage_,clip.samples)||Overlaps(room_.storage_,clip.samples)) return false;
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
        (params.reverbSend!=0&&!room_.Prepared())||
        Overlaps(reflectionStorage_,clip.view_.samples)||Overlaps(room_.storage_,clip.view_.samples)) return false;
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
        (params.reflectionCount!=0&&reflectionStorage_.empty())||
        (params.reverbSend!=0&&!room_.Prepared())) return false;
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
    room_.ResetHistory();
}

void MixerV1::BeginOutputGainTransition(std::uint32_t milliseconds) noexcept {
    outputRampRemaining_ = (sampleRate_ * milliseconds + 999u) / 1000u;
    if (outputRampRemaining_ == 0) outputGain_ = targetOutputGain_;
}

void MixerV1::AdvanceOutputGain() noexcept {
    if (outputRampRemaining_ == 0) return;
    outputGain_ += (targetOutputGain_ - outputGain_) / double(outputRampRemaining_);
    if (--outputRampRemaining_ == 0) outputGain_ = targetOutputGain_;
}

bool MixerV1::SetOutputGain(OutputGainParamsV1 params) noexcept {
    if (capacity_ == 0 || !IsValidOutputGainParamsV1(params)) return false;
    targetOutputGain_ = params.gain;
    if (!outputMuted_) BeginOutputGainTransition(params.transitionMilliseconds);
    return true;
}

bool MixerV1::SetOutputMuted(bool muted, std::uint32_t unmuteMilliseconds) noexcept {
    if (capacity_ == 0 || unmuteMilliseconds > kMaxTransitionMillisecondsV1) return false;
    if (muted == outputMuted_) return true;
    outputMuted_ = muted;
    if (muted) {
        outputGain_ = 0.0;
        outputRampRemaining_ = 0;
    } else {
        BeginOutputGainTransition(unmuteMilliseconds);
    }
    return true;
}

bool MixerV1::Render(std::span<float> output) noexcept {
    if (capacity_ == 0 || output.size() % 2 != 0 ||
        output.size() / 2 > kMaxBlockFramesV1) return false;
    if (output.empty()) return true;
    if(Overlaps(output,reflectionStorage_)||Overlaps(output,room_.storage_)) return false;
    // Validate the entire destination against live clip storage before writing
    // any output or updating a cursor. In-place mixing into a clip is invalid.
    for (std::uint32_t slot = 0; slot < capacity_; ++slot) {
        const Voice& voice = voices_[slot];
        if (voice.active && Overlaps(output, voice.clip.samples)) return false;
    }
    if (activeVoiceCount_ == 0&&!room_.NeedsProcessing()) {
        // Output control follows rendered time even during a silent block.
        const auto advancing = std::min<std::size_t>(output.size()/2, outputRampRemaining_);
        for(std::size_t i=0;i<advancing;++i) AdvanceOutputGain();
        std::fill(output.begin(), output.end(), 0.0f);
        return true;
    }

    for (std::size_t frame = 0; frame < output.size() / 2; ++frame) {
        double left = 0.0;
        double right = 0.0;
        double roomInput=0;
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
                voice.roomSend+=(voice.targetRoomSend-voice.roomSend)/remaining;
                if (--voice.rampRemaining == 0) {
                    voice.leftGain = voice.targetLeft;
                    voice.rightGain = voice.targetRight;
                    voice.rate = voice.targetRate;
                    voice.highGain = voice.targetHigh;
                    voice.roomSend=voice.targetRoomSend;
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
            if(voice.roomSend!=0) roomInput+=.5*(a*voice.leftGain+b*voice.rightGain)*voice.roomSend;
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
        room_.MixSample(std::clamp(roomInput,-1.0,1.0),left,right);
        AdvanceOutputGain();
        if (outputMuted_ || outputGain_ == 0.0) {
            output[frame * 2] = output[frame * 2 + 1] = 0.0f;
        } else {
            // Keep the historical unity path arithmetically identical.
            if (outputGain_ != 1.0) {
                left *= outputGain_; right *= outputGain_;
            }
            output[frame * 2] = static_cast<float>(std::clamp(left, -1.0, 1.0));
            output[frame * 2 + 1] = static_cast<float>(std::clamp(right, -1.0, 1.0));
        }
    }
    return true;
}

} // namespace black::echo
