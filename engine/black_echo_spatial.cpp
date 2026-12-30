#include "black_echo_spatial.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace black::echo {
namespace {
using D3=std::array<double,3>;
D3 DoubleVec(math::Vec3 v) noexcept { return {double(v.x),double(v.y),double(v.z)}; }
bool Finite(D3 v) noexcept { return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]); }
double Length(D3 v) noexcept { return std::hypot(v[0],v[1],v[2]); }
D3 Cross(D3 a,D3 b) noexcept {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
double Dot(D3 a,D3 b) noexcept { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
bool Normalize(D3& v,double minLength=0) noexcept {
    if (!Finite(v)) return false;
    const auto length=Length(v);
    if (!(length>minLength) || !std::isfinite(length)) return false;
    for (auto& component:v) component/=length;
    return true;
}
D3 Difference(D3 a,D3 b) noexcept {return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
double RangeAttenuation(double distance,SpatialEmitterV1 emitter) noexcept {
    const double near=emitter.nearDistance,far=emitter.farDistance;
    if(distance>=far) return 0;
    if(distance<=near) return 1;
    const double t=std::clamp((distance-near)/(far-near),0.0,1.0);
    const double remaining=1.0-t;
    const double fade=remaining*remaining*(1.0+2.0*t);
    return (near/(near+double(emitter.rolloff)*(distance-near)))*fade;
}
bool ValidBox(const AcousticOccluderV1& box) noexcept {
    const auto lo=DoubleVec(box.minimum),hi=DoubleVec(box.maximum);
    if(!Finite(lo)||!Finite(hi)||!std::isfinite(box.broadLossDbPerMetre)||
       !std::isfinite(box.extraHighLossDbPerMetre)||box.broadLossDbPerMetre<0||
       box.broadLossDbPerMetre>120||box.extraHighLossDbPerMetre<0||
       box.extraHighLossDbPerMetre>120) return false;
    for(std::size_t i=0;i<3;++i) if(!(lo[i]<hi[i])) return false;
    return true;
}
double CrossingMetres(D3 start,D3 delta,double distance,const AcousticOccluderV1& box) noexcept {
    if(distance==0) return 0;
    const auto lo=DoubleVec(box.minimum),hi=DoubleVec(box.maximum);
    double enter=0,exit=1;
    for(std::size_t i=0;i<3;++i) {
        if(delta[i]==0) {
            if(start[i]<=lo[i]||start[i]>=hi[i]) return 0;
        } else {
            double a=(lo[i]-start[i])/delta[i],b=(hi[i]-start[i])/delta[i];
            if(a>b) std::swap(a,b);
            enter=std::max(enter,a);exit=std::min(exit,b);
            if(enter>=exit) return 0;
        }
    }
    return (exit-enter)*distance;
}
constexpr double kDbToNeper=0.1151292546497022842;
bool UnitGain(float v) noexcept {return std::isfinite(v)&&v>=0&&v<=1;}
bool Overlap(std::span<const float> a,std::span<const float> b) noexcept {
    if(a.empty()||b.empty()) return false;
    const std::less<const float*> less;
    return less(a.data(),b.data()+b.size())&&less(b.data(),a.data()+a.size());
}
} // namespace

bool PrepareSpatialListenerV1(SpatialListenerV1 listener,PreparedSpatialListenerV1& output) noexcept {
    const auto position=DoubleVec(listener.position);
    auto forward=DoubleVec(listener.forward),up=DoubleVec(listener.up);
    const auto velocity=DoubleVec(listener.velocity);
    if (!Finite(position)||!Finite(velocity)||!Normalize(forward)||!Normalize(up)) return false;
    auto right=Cross(forward,up);
    // Axis normalization makes this a relative sine-of-angle threshold.
    if (!Normalize(right,1e-6)) return false;
    PreparedSpatialListenerV1 candidate;
    candidate.position_=position;
    candidate.right_=right;
    candidate.velocity_=velocity;
    candidate.valid_=true;
    output=candidate;
    return true;
}

bool EvaluateSpatialEmitterV1(const PreparedSpatialListenerV1& listener,SpatialEmitterV1 emitter,
                              SpatialEvaluationV1& output) noexcept {
    const auto source=DoubleVec(emitter.position);
    const auto velocity=DoubleVec(emitter.velocity);
    if (!listener.valid_||!Finite(source)||!Finite(velocity)||
        !std::isfinite(emitter.dopplerStrength)||emitter.dopplerStrength<0||emitter.dopplerStrength>1||
        emitter.transitionMilliseconds>kMaxTransitionMillisecondsV1||!std::isfinite(emitter.gain)||
        emitter.gain<0||emitter.gain>kMaxVoiceGainV1||
        !std::isfinite(emitter.nearDistance)||!std::isfinite(emitter.farDistance)||
        !(emitter.nearDistance>0)||!(emitter.farDistance>emitter.nearDistance)||
        !std::isfinite(emitter.rolloff)||emitter.rolloff<0||emitter.rolloff>16) return false;
    const D3 delta{source[0]-listener.position_[0],source[1]-listener.position_[1],
                   source[2]-listener.position_[2]};
    const double distance=Length(delta);
    double pan=0;
    if(distance>0)
        pan=std::clamp(Dot(delta,listener.right_)/std::max(double(emitter.nearDistance),distance),-1.0,1.0);
    const double attenuation=RangeAttenuation(distance,emitter);
    // Radial velocity projected on listener-to-emitter direction. Limit
    // radial speeds to a subsonic range, and bound the final mixer pitch.
    double rate=1.0;
    if (distance>0 && emitter.dopplerStrength>0) {
        constexpr double soundSpeed=343.0, radialLimit=0.75*soundSpeed;
        const D3 direction{delta[0]/distance,delta[1]/distance,delta[2]/distance};
        const double listenerRadial=std::clamp(Dot(listener.velocity_,direction)*emitter.dopplerStrength,
                                               -radialLimit,radialLimit);
        const double emitterRadial=std::clamp(Dot(velocity,direction)*emitter.dopplerStrength,
                                              -radialLimit,radialLimit);
        rate=std::clamp((soundSpeed+listenerRadial)/(soundSpeed+emitterRadial),
                        double(kMinPlaybackRateV1),double(kMaxPlaybackRateV1));
    }
    SpatialEvaluationV1 candidate;
    candidate.distance=distance;
    candidate.attenuation=static_cast<float>(std::clamp(attenuation,0.0,1.0));
    candidate.voice={emitter.gain*candidate.attenuation,static_cast<float>(pan),
                     emitter.loop,PanLawV1::EqualPower,static_cast<float>(rate),
                     emitter.transitionMilliseconds};
    if (!std::isfinite(distance)||!IsValidVoiceParamsV1(candidate.voice)) return false;
    output=candidate;
    return true;
}

bool EvaluateAcousticEmitterV1(const PreparedSpatialListenerV1& listener,SpatialEmitterV1 emitter,
                               std::span<const AcousticOccluderV1> occluders,
                               AcousticEvaluationV1& output) noexcept {
    if (occluders.size()>kMaxAcousticOccludersV1) return false;
    AcousticEvaluationV1 candidate;
    if (!EvaluateSpatialEmitterV1(listener,emitter,candidate.spatial)) return false;
    const auto source=DoubleVec(emitter.position);
    const D3 delta{source[0]-listener.position_[0],source[1]-listener.position_[1],
                   source[2]-listener.position_[2]};
    double broadDb=0,highDb=0;
    for (const auto& box:occluders) {
        if(!ValidBox(box)) return false;
        const double thickness=CrossingMetres(listener.position_,delta,candidate.spatial.distance,box);
        if(thickness==0) continue;
        candidate.crossedMetres+=thickness;
        ++candidate.occluders;
        broadDb+=thickness*box.broadLossDbPerMetre;
        highDb+=thickness*box.extraHighLossDbPerMetre;
    }
    // Amplitude, not power. A completely opaque accumulated path can
    // underflow safely to exact zero. Identity with no loss is exact.
    candidate.transmission=static_cast<float>(std::exp(-broadDb*kDbToNeper));
    candidate.highFrequencyGain=static_cast<float>(std::exp(-highDb*kDbToNeper));
    candidate.spatial.voice.gain*=candidate.transmission;
    candidate.spatial.voice.highFrequencyGain=candidate.highFrequencyGain;
    if (!std::isfinite(candidate.crossedMetres)||!IsValidVoiceParamsV1(candidate.spatial.voice)) return false;
    output=candidate;
    return true;
}

bool EvaluateFirstReflectionsV1(const PreparedSpatialListenerV1& listener,SpatialEmitterV1 emitter,
    std::span<const AcousticReflectorV1> surfaces,std::span<const AcousticOccluderV1> occluders,
    ReflectionEvaluationV1& output) noexcept {
    if(surfaces.size()>kMaxReflectionSurfacesV1||occluders.size()>kMaxAcousticOccludersV1) return false;
    SpatialEvaluationV1 direct;
    if(!EvaluateSpatialEmitterV1(listener,emitter,direct)) return false;
    for(const auto& box:occluders) if(!ValidBox(box)) return false;
    ReflectionEvaluationV1 candidate;
    const D3 source=DoubleVec(emitter.position);
    constexpr double speed=343.0;
    for(std::size_t index=0;index<surfaces.size();++index) {
        const auto& surface=surfaces[index];
        const D3 lo=DoubleVec(surface.minimum),hi=DoubleVec(surface.maximum);
        if(!Finite(lo)||!Finite(hi)||!UnitGain(surface.reflectivity)||!UnitGain(surface.highFrequencyGain))
            return false;
        std::size_t axis=3;
        for(std::size_t i=0;i<3;++i) {
            if(lo[i]>hi[i]) return false;
            if(lo[i]==hi[i]) {if(axis!=3) return false;axis=i;}
        }
        if(axis==3) return false;
        const double listenerSide=listener.position_[axis]-lo[axis];
        const double sourceSide=source[axis]-lo[axis];
        if(listenerSide==0||sourceSide==0||(listenerSide<0)!=(sourceSide<0)||surface.reflectivity==0)
            continue;
        // Image-source line intersects the reflecting plane at the specular
        // point. Use same-side distances to avoid a signed denominator.
        const double t=std::abs(listenerSide)/(std::abs(listenerSide)+std::abs(sourceSide));
        D3 bounce{};
        bool inside=true;
        for(std::size_t i=0;i<3;++i) {
            bounce[i]=i==axis ? lo[i] : (1-t)*listener.position_[i]+t*source[i];
            if(bounce[i]<lo[i]||bounce[i]>hi[i]) inside=false;
        }
        if(!inside) continue;
        const D3 first=Difference(bounce,listener.position_),second=Difference(source,bounce);
        const double d1=Length(first),d2=Length(second),travel=d1+d2;
        const double delay=std::max(0.0,travel-direct.distance)/speed;
        const double atten=RangeAttenuation(travel,emitter);
        if(atten==0||delay>kMaxReflectionDelaySecondsV1) continue;
        double broadDb=0,highDb=0;
        for(const auto& box:occluders) {
            const double thickness=CrossingMetres(listener.position_,first,d1,box)+
                                   CrossingMetres(bounce,second,d2,box);
            broadDb+=thickness*box.broadLossDbPerMetre;
            highDb+=thickness*box.extraHighLossDbPerMetre;
        }
        const float amplitude=static_cast<float>(emitter.gain*atten*surface.reflectivity*std::exp(-broadDb*kDbToNeper));
        if(amplitude==0) continue;
        const double pan=std::clamp(Dot(first,listener.right_)/std::max(double(emitter.nearDistance),d1),-1.0,1.0);
        ReflectionPathV1 path;
        path.bounce=bounce;path.travelMetres=travel;path.surfaceIndex=static_cast<std::uint32_t>(index);
        path.tap={delay,amplitude*static_cast<float>(std::sqrt(.5*(1-pan))),
                  amplitude*static_cast<float>(std::sqrt(.5*(1+pan))),
                  static_cast<float>(surface.highFrequencyGain*std::exp(-highDb*kDbToNeper))};
        ++candidate.eligibleCount;
        std::size_t pos=0;
        while(pos<candidate.count&&candidate.paths[pos].travelMetres<=travel) ++pos;
        if(pos>=kMaxReflectionTapsV1) continue;
        if(candidate.count<kMaxReflectionTapsV1) ++candidate.count;
        for(std::size_t i=candidate.count-1;i>pos;--i) candidate.paths[i]=candidate.paths[i-1];
        candidate.paths[pos]=path;
    }
    output=candidate;
    return true;
}

std::size_t ReflectionDelayV1::RequiredHistoryFrames(std::uint32_t sampleRate) noexcept {
    if(sampleRate<kMinSampleRateV1||sampleRate>kMaxSampleRateV1) return 0;
    return (sampleRate+3u)/4u+2u; // ceil(0.25 * rate) plus interpolation guard
}
bool ReflectionDelayV1::Prepare(std::uint32_t sampleRate,std::span<float> history) noexcept {
    const auto required=RequiredHistoryFrames(sampleRate);
    if(required==0||history.size()<required) return false;
    history_=history.first(required);
    std::fill(history_.begin(),history_.end(),0.0f);
    sampleRate_=sampleRate;write_=count_=0;
    alpha_=-std::expm1(-6.2831853071795864769*1000.0/double(sampleRate));
    return true;
}
bool ReflectionDelayV1::SetTaps(std::span<const ReflectionTapV1> taps) noexcept {
    if(sampleRate_==0||taps.size()>kMaxReflectionTapsV1) return false;
    std::array<TapState,kMaxReflectionTapsV1> candidate{};
    for(std::size_t i=0;i<taps.size();++i) {
        const auto& tap=taps[i];
        if(!std::isfinite(tap.delaySeconds)||tap.delaySeconds<0||tap.delaySeconds>kMaxReflectionDelaySecondsV1||
           !std::isfinite(tap.leftGain)||tap.leftGain<0||tap.leftGain>kMaxVoiceGainV1||
           !std::isfinite(tap.rightGain)||tap.rightGain<0||tap.rightGain>kMaxVoiceGainV1||
           !UnitGain(tap.highFrequencyGain)) return false;
        candidate[i]={tap.delaySeconds*sampleRate_,0,tap.leftGain,tap.rightGain,tap.highFrequencyGain};
    }
    taps_=candidate;count_=taps.size();
    return true;
}
bool ReflectionDelayV1::Render(std::span<const float> mono,std::span<float> stereo) noexcept {
    if(sampleRate_==0||mono.size()>kMaxBlockFramesV1||stereo.size()!=2*mono.size()||
       Overlap(mono,history_)||Overlap(stereo,history_)||Overlap(mono,stereo)) return false;
    for(float sample:mono) if(!std::isfinite(sample)||sample<-1||sample>1) return false;
    const std::size_t length=history_.size();
    for(std::size_t frame=0;frame<mono.size();++frame) {
        history_[write_]=mono[frame];
        double left=0,right=0;
        for(std::size_t i=0;i<count_;++i) {
            auto& tap=taps_[i];
            const auto whole=static_cast<std::size_t>(tap.frames);
            const double fraction=tap.frames-double(whole);
            const auto newer=(write_+length-whole)%length;
            const auto older=newer==0 ? length-1 : newer-1;
            double sample=history_[newer];
            if(fraction!=0) sample+=(double(history_[older])-sample)*fraction;
            tap.low+=alpha_*(sample-tap.low);
            if(tap.high!=1) sample=tap.low+tap.high*(sample-tap.low);
            left+=sample*tap.left;right+=sample*tap.right;
        }
        stereo[2*frame]=static_cast<float>(std::clamp(left,-1.0,1.0));
        stereo[2*frame+1]=static_cast<float>(std::clamp(right,-1.0,1.0));
        if(++write_==length) write_=0;
    }
    return true;
}

} // namespace black::echo
