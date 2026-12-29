#include "black_horizon.h"

#include <algorithm>
#include <cmath>

namespace black::horizon {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kEpsilon = 1.0e-7f;
float Dot(const Float3& a, const Float3& b) noexcept {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
bool Finite(const Float3& v) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}
bool Nonnegative(const Float3& v) noexcept {
    return Finite(v) && v[0]>=0 && v[1]>=0 && v[2]>=0;
}
bool Unit(Float3& v) noexcept {
    if (!Finite(v)) return false;
    const float len2 = Dot(v,v);
    if (!(len2 > kEpsilon) || !std::isfinite(len2)) return false;
    const float inv = 1.0f/std::sqrt(len2);
    for (float& x : v) x*=inv;
    return true;
}
} // namespace

bool Validate(const DirectionalLight& l) noexcept {
    auto d=l.directionToLight;
    return Unit(d) && Nonnegative(l.color) &&
           std::isfinite(l.illuminanceLux) && l.illuminanceLux>=0;
}
bool Validate(const Surface& s) noexcept {
    return Nonnegative(s.baseColor) && s.baseColor[0]<=1 && s.baseColor[1]<=1 &&
           s.baseColor[2]<=1 && std::isfinite(s.metallic) && s.metallic>=0 &&
           s.metallic<=1 && std::isfinite(s.roughness) &&
           s.roughness>=0.045f && s.roughness<=1;
}
bool Validate(const LightingEnvironment& e) noexcept {
    return Nonnegative(e.ambientRadiance);
}
bool Validate(const SunLightV1& sun) noexcept {
    return Validate(sun.directional) &&
           std::isfinite(sun.angularDiameterRadians) &&
           sun.angularDiameterRadians>0.0f &&
           sun.angularDiameterRadians<=kPi;
}
bool Validate(const SceneLightingV1& lighting) noexcept {
    return Validate(lighting.sun) && Validate(lighting.environment);
}
bool SunDirectionToLightFromAnglesV1(float azimuthRadians,
                                     float elevationRadians,
                                     Float3& outputDirection) noexcept {
    if (!std::isfinite(azimuthRadians) ||
        !std::isfinite(elevationRadians) ||
        elevationRadians < -0.5f*kPi ||
        elevationRadians > 0.5f*kPi)
        return false;
    const float azimuth=std::remainder(azimuthRadians,2.0f*kPi);
    const float cosElevation=std::cos(elevationRadians);
    Float3 direction{
        cosElevation*std::sin(azimuth),
        std::sin(elevationRadians),
        cosElevation*std::cos(azimuth)};
    if (!Unit(direction)) return false;
    outputDirection=direction;
    return true;
}
Float3 EvaluateDirect(const DirectionalLight& l, const Surface& s,
                      const Float3& normal, const Float3& directionToViewer) noexcept {
    Float3 result{};
    // Disabled and chromatically black lights are exact no-ops. Rejecting
    // them before validation/normalization avoids needless BRDF work while
    // preserving the existing fail-closed result for every other input.
    if (l.illuminanceLux==0.0f || l.color==Float3{}) return result;
    if (!Validate(l) || !Validate(s)) return result;
    auto n=normal, v=directionToViewer, light=l.directionToLight;
    if (!Unit(n) || !Unit(v) || !Unit(light)) return result;
    const float nl=std::max(0.0f,Dot(n,light));
    const float nv=std::max(0.0f,Dot(n,v));
    if (nl<=0 || nv<=0 || l.illuminanceLux==0) return result;
    Float3 halfVector{light[0]+v[0],light[1]+v[1],light[2]+v[2]};
    if (!Unit(halfVector)) return result;
    const float nh=std::max(0.0f,Dot(n,halfVector));
    const float vh=std::max(0.0f,Dot(v,halfVector));
    const float alpha=s.roughness*s.roughness;
    const float a2=alpha*alpha;
    const float denom=nh*nh*(a2-1.0f)+1.0f;
    const float d=a2/(kPi*denom*denom);
    const float k=(s.roughness+1.0f)*(s.roughness+1.0f)/8.0f;
    const auto g1=[k](float x){return x/(x*(1.0f-k)+k);};
    const float geometry=g1(nl)*g1(nv);
    const float fresnelFactor=std::pow(1.0f-vh,5.0f);
    for (int i=0;i<3;++i) {
        const float f0=0.04f*(1.0f-s.metallic)+s.baseColor[i]*s.metallic;
        const float fresnel=f0+(1.0f-f0)*fresnelFactor;
        const float specular=d*geometry*fresnel/(4.0f*nl*nv+kEpsilon);
        const float diffuse=(1.0f-fresnel)*(1.0f-s.metallic)*s.baseColor[i]/kPi;
        result[i]=(diffuse+specular)*l.color[i]*l.illuminanceLux*nl;
    }
    return result;
}
Float3 EvaluateAmbient(const LightingEnvironment& e,const Surface& s) noexcept {
    if (!Validate(e) || !Validate(s)) return {};
    return {e.ambientRadiance[0]*s.baseColor[0]*(1.0f-s.metallic),
            e.ambientRadiance[1]*s.baseColor[1]*(1.0f-s.metallic),
            e.ambientRadiance[2]*s.baseColor[2]*(1.0f-s.metallic)};
}
} // namespace black::horizon
