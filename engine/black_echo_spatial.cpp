#include "black_echo_spatial.h"

#include <algorithm>
#include <cmath>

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
    const double near=emitter.nearDistance,far=emitter.farDistance;
    double pan=0, attenuation=1;
    if (distance>0) {
        // Divide by at least the near radius so passing through the listener
        // does not abruptly flip hard left to hard right.
        pan=std::clamp(Dot(delta,listener.right_)/std::max(near,distance),-1.0,1.0);
    }
    if (distance>=far) attenuation=0;
    else if (distance>near) {
        const double t=std::clamp((distance-near)/(far-near),0.0,1.0);
        const double remaining=1.0-t;
        // Algebraically equivalent to 1-smoothstep(t), with stable behavior
        // close to the far radius (avoid cancellation).
        const double fade=remaining*remaining*(1.0+2.0*t);
        attenuation=(near/(near+double(emitter.rolloff)*(distance-near)))*fade;
    }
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

} // namespace black::echo
