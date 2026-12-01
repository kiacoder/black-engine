#include "black_horizon_atmosphere.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace black::horizon {
namespace {

constexpr float kDirectionEpsilon = 1.0e-12f;
// Planet-centered positions are float. Around an Earth-size 6.36e6 m
// radius one float ULP is about 0.5 m, so centimeter-scale sphere epsilons
// are numerically meaningless. Keep the geometric boundary tolerance above
// one ULP while still tiny relative to atmosphere scale.
constexpr float kGroundHitEpsilonMeters = 2.0f;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kInvPi = 1.0f/kPi;
constexpr float kInv4Pi = 1.0f/(4.0f*kPi);
constexpr float kGoldenRatioConjugate = 0.6180339887498948482f;

bool Finite(float v) noexcept { return std::isfinite(v); }
bool Finite3(const Float3& v) noexcept {
    return Finite(v[0]) && Finite(v[1]) && Finite(v[2]);
}
bool Nonnegative3(const Float3& v) noexcept {
    return Finite3(v) && v[0] >= 0.0f && v[1] >= 0.0f && v[2] >= 0.0f;
}
float Dot(const Float3& a,const Float3& b) noexcept {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
float Length(const Float3& v) noexcept {
    const float squared=Dot(v,v);
    if (!Finite(squared) || squared < 0.0f)
        return std::numeric_limits<float>::quiet_NaN();
    return std::sqrt(squared);
}
bool Normalize(const Float3& v,Float3& output) noexcept {
    const float length=Length(v);
    if (!Finite(length) || length <= kDirectionEpsilon) return false;
    const float inv=1.0f/length;
    output={v[0]*inv,v[1]*inv,v[2]*inv};
    return Finite3(output);
}

struct RaySphereHit {
    float nearT = 0.0f;
    float farT = 0.0f;
};

bool RaySphere(const Float3& origin,const Float3& unitDirection,
               float radius,RaySphereHit& output) noexcept {
    const float b=Dot(origin,unitDirection);
    const float c=Dot(origin,origin)-radius*radius;
    const float discriminant=b*b-c;
    if (!Finite(discriminant) || discriminant < 0.0f) return false;
    const float root=std::sqrt((std::max)(0.0f,discriminant));
    const float nearT=-b-root;
    const float farT=-b+root;
    if (!Finite(nearT) || !Finite(farT)) return false;
    output={nearT,farT};
    return true;
}

Float3 AddScaled(const Float3& origin,const Float3& direction,
                 float distance) noexcept {
    return {
        origin[0]+direction[0]*distance,
        origin[1]+direction[1]*distance,
        origin[2]+direction[2]*distance};
}

struct AtmosphereBoundaryHit {
    float distanceMeters=0.0f;
    bool ground=false;
};

bool DistanceToNearestAtmosphereBoundary(
    const AtmosphereSettingsV1& s,
    const Float3& position,
    const Float3& unitDirection,
    AtmosphereBoundaryHit& output) noexcept {
    const float radius=Length(position);
    if (!Finite(radius) ||
        radius<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        radius>s.atmosphereRadiusMeters+kGroundHitEpsilonMeters)
        return false;

    RaySphereHit topHit{};
    if (!RaySphere(
            position,unitDirection,s.atmosphereRadiusMeters,topHit) ||
        topHit.farT<=kGroundHitEpsilonMeters)
        return false;
    float distance=topHit.farT;
    bool ground=false;

    RaySphereHit groundHit{};
    if (RaySphere(
            position,unitDirection,s.planetRadiusMeters,groundHit)) {
        float groundDistance=-1.0f;
        if (groundHit.nearT>kGroundHitEpsilonMeters)
            groundDistance=groundHit.nearT;
        else if (radius<=s.planetRadiusMeters+kGroundHitEpsilonMeters &&
                 Dot(position,unitDirection)<0.0f)
            groundDistance=0.0f;
        if (groundDistance>=0.0f &&
            groundDistance<distance-kGroundHitEpsilonMeters) {
            distance=groundDistance;
            ground=true;
        }
    }
    if (!Finite(distance) || distance<0.0f) return false;
    output={distance,ground};
    return true;
}

Float3 FibonacciSphereDirection(
    std::uint32_t index,std::uint32_t count) noexcept {
    const float n=static_cast<float>(count);
    const float y=1.0f-
        2.0f*(static_cast<float>(index)+0.5f)/n;
    const float radial=std::sqrt((std::max)(0.0f,1.0f-y*y));
    const float phase=
        2.0f*kPi*std::fmod(
            static_cast<float>(index)*kGoldenRatioConjugate,1.0f);
    return {
        radial*std::cos(phase),
        y,
        radial*std::sin(phase)};
}

bool MediumComponents(
    const AtmosphereSettingsV1& s,
    float altitude,
    Float3& rayleighScattering,
    Float3& mieScattering,
    Float3& extinction) noexcept {
    AtmosphereDensityV1 density{};
    if (!AtmosphereDensityAtAltitudeV1(s,altitude,density))
        return false;
    for (std::size_t c=0;c<3;++c) {
        rayleighScattering[c]=
            s.rayleighScatteringPerMeter[c]*density.rayleigh;
        mieScattering[c]=
            s.mieScatteringPerMeter[c]*density.mie;
        extinction[c]=
            rayleighScattering[c]+
            s.mieExtinctionPerMeter[c]*density.mie+
            s.ozoneAbsorptionPerMeter[c]*density.ozone;
        if (!Finite(rayleighScattering[c]) ||
            !Finite(mieScattering[c]) ||
            !Finite(extinction[c]) ||
            rayleighScattering[c]<0.0f ||
            mieScattering[c]<0.0f ||
            extinction[c]<
                rayleighScattering[c]+mieScattering[c])
            return false;
    }
    return true;
}

bool MediumCoefficients(
    const AtmosphereSettingsV1& s,
    float altitude,
    Float3& scattering,
    Float3& extinction) noexcept {
    Float3 rayleigh{};
    Float3 mie{};
    if (!MediumComponents(s,altitude,rayleigh,mie,extinction))
        return false;
    for (std::size_t c=0;c<3;++c)
        scattering[c]=rayleigh[c]+mie[c];
    return true;
}

float RayleighPhase(float cosine) noexcept {
    const float clamped=(std::clamp)(cosine,-1.0f,1.0f);
    return 3.0f*(1.0f+clamped*clamped)/(16.0f*kPi);
}

float CornetteShanksMiePhase(float g,float cosine) noexcept {
    const float mu=(std::clamp)(cosine,-1.0f,1.0f);
    const float denominatorBase=(std::max)(
        1.0e-6f,1.0f+g*g-2.0f*g*mu);
    const float normalization=
        3.0f/(8.0f*kPi)*
        (1.0f-g*g)/(2.0f+g*g);
    return normalization*(1.0f+mu*mu)/
        std::pow(denominatorBase,1.5f);
}

float FromSubUvToUnit(float u,float resolution) noexcept {
    return (u-0.5f/resolution)*
        (resolution/(resolution-1.0f));
}

float UnitToSubUv(float u,float resolution) noexcept {
    return (
        (std::clamp)(u,0.0f,1.0f)*(resolution-1.0f)+0.5f)/
        resolution;
}

struct BilinearFootprint {
    std::uint32_t x0=0,x1=0,y0=0,y1=0;
    float tx=0.0f,ty=0.0f;
};

BilinearFootprint LutFootprint(
    float u,float v,std::uint32_t width,std::uint32_t height) noexcept {
    const float px=(std::clamp)(
        u*static_cast<float>(width)-0.5f,
        0.0f,static_cast<float>(width-1u));
    const float py=(std::clamp)(
        v*static_cast<float>(height)-0.5f,
        0.0f,static_cast<float>(height-1u));
    const auto x0=static_cast<std::uint32_t>(std::floor(px));
    const auto y0=static_cast<std::uint32_t>(std::floor(py));
    const auto x1=(std::min)(x0+1u,width-1u);
    const auto y1=(std::min)(y0+1u,height-1u);
    return {
        x0,x1,y0,y1,
        px-static_cast<float>(x0),
        py-static_cast<float>(y0)};
}

Float3 Bilinear(
    const Float3& c00,const Float3& c10,
    const Float3& c01,const Float3& c11,
    float tx,float ty) noexcept {
    Float3 result{};
    for (std::size_t c=0;c<3;++c) {
        const float a=c00[c]+(c10[c]-c00[c])*tx;
        const float b=c01[c]+(c11[c]-c01[c])*tx;
        result[c]=a+(b-a)*ty;
    }
    return result;
}

struct CpuSkyTexelCache {
    std::array<Float3,kAtmosphereTransmittanceLutWidthV1*kAtmosphereTransmittanceLutHeightV1> trans{};
    std::array<bool,kAtmosphereTransmittanceLutWidthV1*kAtmosphereTransmittanceLutHeightV1> transReady{};
    std::array<Float3,kAtmosphereMultipleScatteringLutWidthV1*kAtmosphereMultipleScatteringLutHeightV1> multi{};
    std::array<bool,kAtmosphereMultipleScatteringLutWidthV1*kAtmosphereMultipleScatteringLutHeightV1> multiReady{};
};
bool SampleCpuTransmittanceLut(
    const AtmosphereSettingsV1& s,float u,float v,
    Float3& output,CpuSkyTexelCache* cache=nullptr) noexcept {
    const auto fp=LutFootprint(
        (std::clamp)(u,0.0f,1.0f),
        (std::clamp)(v,0.0f,1.0f),
        kAtmosphereTransmittanceLutWidthV1,
        kAtmosphereTransmittanceLutHeightV1);
    Float3 samples[4]{};
    const std::uint32_t xs[2]{fp.x0,fp.x1};
    const std::uint32_t ys[2]{fp.y0,fp.y1};
    for (std::uint32_t y=0;y<2;++y) {
        for (std::uint32_t x=0;x<2;++x) {
            const auto index=ys[y]*kAtmosphereTransmittanceLutWidthV1+xs[x];
            if(cache&&cache->transReady[index]){samples[y*2u+x]=cache->trans[index];continue;}
            const float tu=
                (static_cast<float>(xs[x])+0.5f)/
                static_cast<float>(kAtmosphereTransmittanceLutWidthV1);
            const float tv=
                (static_cast<float>(ys[y])+0.5f)/
                static_cast<float>(kAtmosphereTransmittanceLutHeightV1);
            Float3 position{};
            Float3 direction{};
            if (!AtmosphereTransmittanceLutUvToRayV1(
                    s,tu,tv,position,direction) ||
                !EvaluateAtmosphereTransmittanceToSpaceV1(
                    s,position,direction,
                    kAtmosphereTransmittanceSamplesV1,
                    samples[y*2u+x]))
                return false;
            if(cache){cache->trans[index]=samples[y*2u+x];cache->transReady[index]=true;}
        }
    }
    output=Bilinear(
        samples[0],samples[1],samples[2],samples[3],fp.tx,fp.ty);
    return Finite3(output);
}

bool SampleCpuMultipleScatteringLut(
    const AtmosphereSettingsV1& s,float u,float v,
    Float3& output,CpuSkyTexelCache* cache=nullptr) noexcept {
    const auto fp=LutFootprint(
        (std::clamp)(u,0.0f,1.0f),
        (std::clamp)(v,0.0f,1.0f),
        kAtmosphereMultipleScatteringLutWidthV1,
        kAtmosphereMultipleScatteringLutHeightV1);
    Float3 samples[4]{};
    const std::uint32_t xs[2]{fp.x0,fp.x1};
    const std::uint32_t ys[2]{fp.y0,fp.y1};
    for (std::uint32_t y=0;y<2;++y) {
        for (std::uint32_t x=0;x<2;++x) {
            const auto index=ys[y]*kAtmosphereMultipleScatteringLutWidthV1+xs[x];
            if(cache&&cache->multiReady[index]){samples[y*2u+x]=cache->multi[index];continue;}
            const float tu=
                (static_cast<float>(xs[x])+0.5f)/
                static_cast<float>(
                    kAtmosphereMultipleScatteringLutWidthV1);
            const float tv=
                (static_cast<float>(ys[y])+0.5f)/
                static_cast<float>(
                    kAtmosphereMultipleScatteringLutHeightV1);
            Float3 position{};
            Float3 sun{};
            if (!AtmosphereMultipleScatteringLutUvToStateV1(
                    s,tu,tv,position,sun) ||
                !EvaluateAtmosphereMultipleScatteringV1(
                    s,position,sun,
                    kAtmosphereMultipleScatteringDirectionsV1,
                    kAtmosphereMultipleScatteringRaySamplesV1,
                    samples[y*2u+x]))
                return false;
            if(cache){cache->multi[index]=samples[y*2u+x];cache->multiReady[index]=true;}
        }
    }
    output=Bilinear(
        samples[0],samples[1],samples[2],samples[3],fp.tx,fp.ty);
    return Finite3(output);
}

} // namespace

bool Validate(const AtmosphereSettingsV1& s) noexcept {
    const float thickness=s.atmosphereRadiusMeters-s.planetRadiusMeters;
    if (!Finite(s.planetRadiusMeters) || !Finite(s.atmosphereRadiusMeters) ||
        s.planetRadiusMeters <= 1.0f ||
        s.atmosphereRadiusMeters <= s.planetRadiusMeters ||
        !Finite(thickness) || thickness <= 1.0f)
        return false;
    if (!Nonnegative3(s.rayleighScatteringPerMeter) ||
        !Nonnegative3(s.mieScatteringPerMeter) ||
        !Nonnegative3(s.mieExtinctionPerMeter) ||
        !Nonnegative3(s.ozoneAbsorptionPerMeter) ||
        !Nonnegative3(s.groundAlbedo))
        return false;
    for (std::size_t i=0;i<3;++i) {
        if (s.mieExtinctionPerMeter[i] < s.mieScatteringPerMeter[i] ||
            s.groundAlbedo[i] > 1.0f)
            return false;
    }
    if (!Finite(s.rayleighScaleHeightMeters) ||
        !Finite(s.mieScaleHeightMeters) ||
        s.rayleighScaleHeightMeters <= 0.0f ||
        s.mieScaleHeightMeters <= 0.0f ||
        !Finite(s.miePhaseG) || s.miePhaseG <= -0.999f ||
        s.miePhaseG >= 0.999f ||
        !Finite(s.ozoneCenterHeightMeters) ||
        !Finite(s.ozoneHalfWidthMeters) ||
        s.ozoneCenterHeightMeters < 0.0f ||
        s.ozoneCenterHeightMeters > thickness ||
        s.ozoneHalfWidthMeters <= 0.0f)
        return false;
    return true;
}

bool PackAtmosphereV1(
    const AtmosphereSettingsV1& s,GpuAtmosphereV1& output) noexcept {
    if (!Validate(s)) return false;
    GpuAtmosphereV1 next{};
    next.radiiScaleHeights[0]=s.planetRadiusMeters;
    next.radiiScaleHeights[1]=s.atmosphereRadiusMeters;
    next.radiiScaleHeights[2]=s.rayleighScaleHeightMeters;
    next.radiiScaleHeights[3]=s.mieScaleHeightMeters;
    for (std::size_t i=0;i<3;++i) {
        next.rayleighScattering[i]=s.rayleighScatteringPerMeter[i];
        next.mieScatteringPhase[i]=s.mieScatteringPerMeter[i];
        next.mieExtinction[i]=s.mieExtinctionPerMeter[i];
        next.ozoneAbsorption[i]=s.ozoneAbsorptionPerMeter[i];
        next.groundAlbedo[i]=s.groundAlbedo[i];
    }
    next.mieScatteringPhase[3]=s.miePhaseG;
    next.ozoneLayer[0]=s.ozoneCenterHeightMeters;
    next.ozoneLayer[1]=s.ozoneHalfWidthMeters;
    output=next;
    return true;
}

bool PackAtmosphereViewV1(
    const AtmosphereSettingsV1& s,float cameraAltitude,
    GpuAtmosphereV1& output) noexcept {
    if (!Validate(s) || !Finite(cameraAltitude) ||
        cameraAltitude<0.0f ||
        cameraAltitude>=
            s.atmosphereRadiusMeters-s.planetRadiusMeters)
        return false;
    GpuAtmosphereV1 next{};
    if (!PackAtmosphereV1(s,next))
        return false;
    next.reserved[0]=cameraAltitude;
    output=next;
    return true;
}

bool AtmosphereTransmittanceLutUvToRayV1(
    const AtmosphereSettingsV1& s,float u,float v,
    Float3& outputPosition,Float3& outputDirection) noexcept {
    if (!Validate(s) || !Finite(u) || !Finite(v) ||
        u<0.0f || u>1.0f || v<0.0f || v>1.0f)
        return false;

    const float bottom=s.planetRadiusMeters;
    const float top=s.atmosphereRadiusMeters;
    const float H=std::sqrt((std::max)(0.0f,top*top-bottom*bottom));
    const float rho=H*v;
    const float height=std::sqrt(rho*rho+bottom*bottom);
    const float dMin=top-height;
    const float dMax=rho+H;
    const float d=dMin+u*(dMax-dMin);
    float mu=1.0f;
    if (d>1.0e-3f) {
        mu=(H*H-rho*rho-d*d)/(2.0f*height*d);
        mu=(std::clamp)(mu,-1.0f,1.0f);
    }
    const float sinTheta=std::sqrt((std::max)(0.0f,1.0f-mu*mu));
    const Float3 nextPosition{0.0f,height,0.0f};
    const Float3 nextDirection{sinTheta,mu,0.0f};
    if (!Finite3(nextPosition) || !Finite3(nextDirection))
        return false;
    outputPosition=nextPosition;
    outputDirection=nextDirection;
    return true;
}

bool AtmosphereTransmittanceRayToLutUvV1(
    const AtmosphereSettingsV1& s,const Float3& position,
    const Float3& direction,float& outputU,float& outputV) noexcept {
    if (!Validate(s) || !Finite3(position)) return false;
    Float3 unit{};
    if (!Normalize(direction,unit)) return false;
    const float radius=Length(position);
    if (!Finite(radius) ||
        radius<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        radius>s.atmosphereRadiusMeters+kGroundHitEpsilonMeters)
        return false;

    AtmosphereBoundaryHit boundary{};
    if (!DistanceToNearestAtmosphereBoundary(
            s,position,unit,boundary) ||
        boundary.ground)
        return false;

    const float bottom=s.planetRadiusMeters;
    const float top=s.atmosphereRadiusMeters;
    const float H=std::sqrt((std::max)(0.0f,top*top-bottom*bottom));
    const float rho=std::sqrt((std::max)(
        0.0f,radius*radius-bottom*bottom));
    const float dMin=top-radius;
    const float dMax=rho+H;
    const float denominator=dMax-dMin;
    if (!Finite(H) || H<=0.0f ||
        !Finite(denominator) || denominator<=0.0f)
        return false;

    float u=(boundary.distanceMeters-dMin)/denominator;
    float v=rho/H;
    if (!Finite(u) || !Finite(v)) return false;
    u=(std::clamp)(u,0.0f,1.0f);
    v=(std::clamp)(v,0.0f,1.0f);
    outputU=u;
    outputV=v;
    return true;
}

bool AtmosphereMultipleScatteringLutUvToStateV1(
    const AtmosphereSettingsV1& s,float u,float v,
    Float3& outputPosition,Float3& outputSunDirection) noexcept {
    if (!Validate(s) || !Finite(u) || !Finite(v) ||
        u<0.0f || u>1.0f || v<0.0f || v>1.0f)
        return false;
    const float altitude=
        v*(s.atmosphereRadiusMeters-s.planetRadiusMeters);
    const float radius=s.planetRadiusMeters+altitude;
    const float sunCos=(std::clamp)(2.0f*u-1.0f,-1.0f,1.0f);
    const float sunSin=std::sqrt((std::max)(
        0.0f,1.0f-sunCos*sunCos));
    const Float3 nextPosition{0.0f,radius,0.0f};
    const Float3 nextSun{sunSin,sunCos,0.0f};
    if (!Finite3(nextPosition) || !Finite3(nextSun))
        return false;
    outputPosition=nextPosition;
    outputSunDirection=nextSun;
    return true;
}

bool EvaluateAtmosphereMultipleScatteringV1(
    const AtmosphereSettingsV1& s,const Float3& position,
    const Float3& sunDirection,std::uint32_t directionCount,
    std::uint32_t raySampleCount,Float3& outputPsiMs) noexcept {
    if (!Validate(s) || !Finite3(position) ||
        directionCount==0u || directionCount>512u ||
        raySampleCount==0u || raySampleCount>256u)
        return false;
    const float radius=Length(position);
    if (!Finite(radius) ||
        radius<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        radius>s.atmosphereRadiusMeters+kGroundHitEpsilonMeters)
        return false;
    Float3 sun{};
    if (!Normalize(sunDirection,sun)) return false;

    Float3 l2{};
    Float3 fms{};
    const float inverseDirectionCount=
        1.0f/static_cast<float>(directionCount);

    for (std::uint32_t directionIndex=0;
         directionIndex<directionCount;++directionIndex) {
        const Float3 rayDirection=
            FibonacciSphereDirection(directionIndex,directionCount);
        AtmosphereBoundaryHit boundary{};
        if (!DistanceToNearestAtmosphereBoundary(
                s,position,rayDirection,boundary))
            return false;

        Float3 raySecondOrder{};
        Float3 rayTransfer{};
        Float3 viewTransmittance{1.0f,1.0f,1.0f};

        if (boundary.distanceMeters>kGroundHitEpsilonMeters) {
            const float step=
                boundary.distanceMeters/
                static_cast<float>(raySampleCount);
            if (!Finite(step) || step<=0.0f) return false;

            for (std::uint32_t sampleIndex=0;
                 sampleIndex<raySampleCount;++sampleIndex) {
                const float t=
                    (static_cast<float>(sampleIndex)+0.5f)*step;
                const Float3 samplePosition=
                    AddScaled(position,rayDirection,t);
                const float sampleRadius=Length(samplePosition);
                if (!Finite(sampleRadius)) return false;
                const float altitude=(std::max)(
                    0.0f,sampleRadius-s.planetRadiusMeters);

                Float3 scattering{};
                Float3 extinction{};
                if (!MediumCoefficients(
                        s,altitude,scattering,extinction))
                    return false;

                Float3 sunTransmittance{};
                if (!EvaluateAtmosphereTransmittanceToSpaceV1(
                        s,samplePosition,sun,
                        kAtmosphereTransmittanceSamplesV1,
                        sunTransmittance))
                    return false;

                for (std::size_t channel=0;channel<3;++channel) {
                    const float segmentTransmittance=
                        std::exp(-extinction[channel]*step);
                    if (!Finite(segmentTransmittance))
                        return false;
                    const float segmentScatter=
                        extinction[channel]>1.0e-12f
                            ? scattering[channel]/
                              extinction[channel]*
                              (1.0f-segmentTransmittance)
                            : scattering[channel]*step;
                    const float incoming=
                        viewTransmittance[channel]*segmentScatter;
                    rayTransfer[channel]+=incoming;
                    raySecondOrder[channel]+=
                        incoming*sunTransmittance[channel]*kInv4Pi;
                    viewTransmittance[channel]*=
                        segmentTransmittance;
                }
            }
        }

        if (boundary.ground) {
            const Float3 groundPoint=
                AddScaled(
                    position,rayDirection,boundary.distanceMeters);
            Float3 groundNormal{};
            if (!Normalize(groundPoint,groundNormal))
                return false;
            const float nDotSun=(std::max)(
                0.0f,Dot(groundNormal,sun));
            if (nDotSun>0.0f) {
                Float3 groundSunTransmittance{};
                if (!EvaluateAtmosphereTransmittanceToSpaceV1(
                        s,groundPoint,sun,
                        kAtmosphereTransmittanceSamplesV1,
                        groundSunTransmittance))
                    return false;
                for (std::size_t channel=0;channel<3;++channel) {
                    const float groundRadiance=
                        s.groundAlbedo[channel]*kInvPi*nDotSun*
                        groundSunTransmittance[channel];
                    raySecondOrder[channel]+=
                        viewTransmittance[channel]*groundRadiance;
                }
            }
        }

        for (std::size_t channel=0;channel<3;++channel) {
            l2[channel]+=
                raySecondOrder[channel]*inverseDirectionCount;
            fms[channel]+=
                rayTransfer[channel]*inverseDirectionCount;
        }
    }

    Float3 next{};
    for (std::size_t channel=0;channel<3;++channel) {
        if (!Finite(l2[channel]) || !Finite(fms[channel]) ||
            l2[channel]<0.0f || fms[channel]<0.0f)
            return false;
        const float boundedTransfer=(std::clamp)(
            fms[channel],0.0f,0.999f);
        const float denominator=1.0f-boundedTransfer;
        next[channel]=l2[channel]/denominator;
        if (!Finite(next[channel]) || next[channel]<0.0f)
            return false;
    }
    outputPsiMs=next;
    return true;
}

bool AtmosphereSkyViewLutUvToRayV1(
    const AtmosphereSettingsV1& s,float cameraAltitude,
    const Float3& sunDirection,float u,float v,
    Float3& outputPosition,Float3& outputViewDirection,
    Float3& outputCanonicalSunDirection) noexcept {
    if (!Validate(s) || !Finite(cameraAltitude) ||
        cameraAltitude<0.0f ||
        cameraAltitude>=
            s.atmosphereRadiusMeters-s.planetRadiusMeters ||
        !Finite(u) || !Finite(v) ||
        u<0.0f || u>1.0f || v<0.0f || v>1.0f)
        return false;

    Float3 sun{};
    if (!Normalize(sunDirection,sun)) return false;

    const float width=
        static_cast<float>(kAtmosphereSkyViewLutWidthV1);
    const float height=
        static_cast<float>(kAtmosphereSkyViewLutHeightV1);
    const float unitU=(std::clamp)(
        FromSubUvToUnit(u,width),0.0f,1.0f);
    const float unitV=(std::clamp)(
        FromSubUvToUnit(v,height),0.0f,1.0f);

    const float viewHeight=s.planetRadiusMeters+cameraAltitude;
    const float horizonLength=std::sqrt((std::max)(
        0.0f,
        viewHeight*viewHeight-
            s.planetRadiusMeters*s.planetRadiusMeters));
    const float cosBeta=(std::clamp)(
        horizonLength/viewHeight,0.0f,1.0f);
    const float beta=std::acos(cosBeta);
    const float zenithHorizonAngle=kPi-beta;

    float viewZenithCos=1.0f;
    if (unitV<0.5f) {
        float coord=2.0f*unitV;
        coord=1.0f-coord;
        coord*=coord;
        coord=1.0f-coord;
        viewZenithCos=
            std::cos(zenithHorizonAngle*coord);
    } else {
        float coord=2.0f*unitV-1.0f;
        coord*=coord;
        viewZenithCos=
            std::cos(zenithHorizonAngle+beta*coord);
    }
    viewZenithCos=(std::clamp)(
        viewZenithCos,-1.0f,1.0f);

    const float xCoord=unitU*unitU;
    const float lightViewCos=(std::clamp)(
        1.0f-2.0f*xCoord,-1.0f,1.0f);
    const float viewZenithSin=std::sqrt((std::max)(
        0.0f,1.0f-viewZenithCos*viewZenithCos));
    const float lightViewSin=std::sqrt((std::max)(
        0.0f,1.0f-lightViewCos*lightViewCos));

    const float sunZenithCos=(std::clamp)(
        sun[1],-1.0f,1.0f);
    const float sunZenithSin=std::sqrt((std::max)(
        0.0f,1.0f-sunZenithCos*sunZenithCos));

    const Float3 nextPosition{0.0f,viewHeight,0.0f};
    const Float3 nextView{
        viewZenithSin*lightViewCos,
        viewZenithCos,
        viewZenithSin*lightViewSin};
    const Float3 nextSun{
        sunZenithSin,
        sunZenithCos,
        0.0f};
    if (!Finite3(nextPosition) ||
        !Finite3(nextView) || !Finite3(nextSun))
        return false;
    outputPosition=nextPosition;
    outputViewDirection=nextView;
    outputCanonicalSunDirection=nextSun;
    return true;
}

bool AtmosphereSkyViewRayToLutUvV1(
    const AtmosphereSettingsV1& s,const Float3& cameraPosition,
    const Float3& viewDirection,const Float3& sunDirection,
    float& outputU,float& outputV) noexcept {
    if (!Validate(s) || !Finite3(cameraPosition))
        return false;
    Float3 view{};
    Float3 sun{};
    Float3 up{};
    if (!Normalize(viewDirection,view) ||
        !Normalize(sunDirection,sun) ||
        !Normalize(cameraPosition,up))
        return false;

    const float viewHeight=Length(cameraPosition);
    if (!Finite(viewHeight) ||
        viewHeight<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        viewHeight>=s.atmosphereRadiusMeters)
        return false;

    AtmosphereBoundaryHit boundary{};
    if (!DistanceToNearestAtmosphereBoundary(
            s,cameraPosition,view,boundary))
        return false;

    const float bottom=s.planetRadiusMeters;
    const float horizonLength=std::sqrt((std::max)(
        0.0f,viewHeight*viewHeight-bottom*bottom));
    const float cosBeta=(std::clamp)(
        horizonLength/viewHeight,0.0f,1.0f);
    const float beta=std::acos(cosBeta);
    const float zenithHorizonAngle=kPi-beta;
    if (!Finite(beta) || beta<=1.0e-6f ||
        !Finite(zenithHorizonAngle) ||
        zenithHorizonAngle<=1.0e-6f)
        return false;

    const float viewZenithCos=(std::clamp)(
        Dot(view,up),-1.0f,1.0f);
    const float viewZenithAngle=std::acos(viewZenithCos);
    float unitV=0.0f;
    if (!boundary.ground) {
        float coord=(std::clamp)(
            viewZenithAngle/zenithHorizonAngle,0.0f,1.0f);
        coord=1.0f-coord;
        coord=std::sqrt((std::max)(0.0f,coord));
        coord=1.0f-coord;
        unitV=0.5f*coord;
    } else {
        float coord=(std::clamp)(
            (viewZenithAngle-zenithHorizonAngle)/beta,
            0.0f,1.0f);
        coord=std::sqrt((std::max)(0.0f,coord));
        unitV=0.5f+0.5f*coord;
    }

    const float sunZenithCos=Dot(sun,up);
    Float3 viewHorizontal{
        view[0]-up[0]*viewZenithCos,
        view[1]-up[1]*viewZenithCos,
        view[2]-up[2]*viewZenithCos};
    Float3 sunHorizontal{
        sun[0]-up[0]*sunZenithCos,
        sun[1]-up[1]*sunZenithCos,
        sun[2]-up[2]*sunZenithCos};
    const float viewHorizontalLength=Length(viewHorizontal);
    const float sunHorizontalLength=Length(sunHorizontal);
    float lightViewCos=1.0f;
    if (Finite(viewHorizontalLength) &&
        Finite(sunHorizontalLength) &&
        viewHorizontalLength>1.0e-6f &&
        sunHorizontalLength>1.0e-6f) {
        const float inverseView=1.0f/viewHorizontalLength;
        const float inverseSun=1.0f/sunHorizontalLength;
        for (std::size_t i=0;i<3;++i) {
            viewHorizontal[i]*=inverseView;
            sunHorizontal[i]*=inverseSun;
        }
        lightViewCos=(std::clamp)(
            Dot(viewHorizontal,sunHorizontal),-1.0f,1.0f);
    }
    const float unitU=std::sqrt((std::clamp)(
        -0.5f*lightViewCos+0.5f,0.0f,1.0f));

    const float nextU=UnitToSubUv(
        unitU,static_cast<float>(kAtmosphereSkyViewLutWidthV1));
    const float nextV=UnitToSubUv(
        unitV,static_cast<float>(kAtmosphereSkyViewLutHeightV1));
    if (!Finite(nextU) || !Finite(nextV))
        return false;
    outputU=nextU;
    outputV=nextV;
    return true;
}

bool EvaluateAtmosphereSkyRadianceV1(
    const AtmosphereSettingsV1& s,const Float3& cameraPosition,
    const Float3& viewDirection,const Float3& sunDirection,
    std::uint32_t sampleCount,Float3& output) noexcept {
    if (!Validate(s) || !Finite3(cameraPosition) ||
        sampleCount==0u || sampleCount>128u)
        return false;
    Float3 view{};
    Float3 sun{};
    if (!Normalize(viewDirection,view) ||
        !Normalize(sunDirection,sun))
        return false;

    const float radius=Length(cameraPosition);
    if (!Finite(radius) ||
        radius<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        radius>s.atmosphereRadiusMeters+kGroundHitEpsilonMeters)
        return false;

    AtmosphereBoundaryHit boundary{};
    if (!DistanceToNearestAtmosphereBoundary(
            s,cameraPosition,view,boundary))
        return false;
    // Ground is an optical boundary, not a black void. For very short
    // segments skip volume integration but still evaluate reflected Sun.
    const float cosine=(std::clamp)(
        Dot(sun,view),-1.0f,1.0f);
    const float rayleighPhase=RayleighPhase(cosine);
    const float miePhase=
        CornetteShanksMiePhase(s.miePhaseG,cosine);

    Float3 radiance{};
    Float3 throughput{1.0f,1.0f,1.0f};
    const float inverseSamples=
        1.0f/static_cast<float>(sampleCount);

    for (std::uint32_t i=0;
         i<sampleCount && boundary.distanceMeters>kGroundHitEpsilonMeters;++i) {
        const float s0=static_cast<float>(i)*inverseSamples;
        const float s1=static_cast<float>(i+1u)*inverseSamples;
        const float t0=
            boundary.distanceMeters*s0*s0;
        const float t1=
            boundary.distanceMeters*s1*s1;
        const float dt=t1-t0;
        const float t=t0+0.3f*dt;
        if (!Finite(dt) || dt<=0.0f || !Finite(t))
            return false;

        const Float3 point=AddScaled(cameraPosition,view,t);
        const float pointRadius=Length(point);
        if (!Finite(pointRadius)) return false;
        const float altitude=(std::max)(
            0.0f,pointRadius-s.planetRadiusMeters);

        Float3 rayleigh{};
        Float3 mie{};
        Float3 extinction{};
        if (!MediumComponents(
                s,altitude,rayleigh,mie,extinction))
            return false;

        Float3 sunTransmittance{};
        if (!EvaluateAtmosphereTransmittanceToSpaceV1(
                s,point,sun,
                kAtmosphereTransmittanceSamplesV1,
                sunTransmittance))
            return false;

        Float3 psiMs{};
        if (!EvaluateAtmosphereMultipleScatteringV1(
                s,point,sun,
                kAtmosphereMultipleScatteringDirectionsV1,
                kAtmosphereMultipleScatteringRaySamplesV1,
                psiMs))
            return false;

        for (std::size_t channel=0;channel<3;++channel) {
            const float scattering=
                rayleigh[channel]+mie[channel];
            const float singleSource=
                sunTransmittance[channel]*
                (rayleigh[channel]*rayleighPhase+
                 mie[channel]*miePhase);
            const float source=
                singleSource+psiMs[channel]*scattering;
            const float segmentT=
                std::exp(-extinction[channel]*dt);
            if (!Finite(source) || source<0.0f ||
                !Finite(segmentT))
                return false;
            const float integrated=
                extinction[channel]>1.0e-12f
                    ? source/extinction[channel]*
                      (1.0f-segmentT)
                    : source*dt;
            radiance[channel]+=
                throughput[channel]*integrated;
            throughput[channel]*=segmentT;
            if (!Finite(radiance[channel]) ||
                !Finite(throughput[channel]))
                return false;
        }
    }

    if (boundary.ground) {
        const Float3 point=AddScaled(cameraPosition,view,boundary.distanceMeters);
        Float3 normal{};
        if(!Normalize(point,normal))return false;
        const float cosineSun=(std::max)(0.0f,Dot(normal,sun));
        if(cosineSun>0.0f) {
            // Project to the physical sphere; avoids a rounded hit lying
            // slightly inside it. Unit-Sun Lambertian boundary radiance.
            const Float3 surface{normal[0]*s.planetRadiusMeters,
                normal[1]*s.planetRadiusMeters,normal[2]*s.planetRadiusMeters};
            Float3 solar{};
            if(!EvaluateAtmosphereTransmittanceToSpaceV1(
                s,surface,sun,kAtmosphereTransmittanceSamplesV1,solar))return false;
            for(int ch=0;ch<3;++ch)
                radiance[ch]+=throughput[ch]*s.groundAlbedo[ch]*kInvPi*cosineSun*solar[ch];
        }
    }
    output=radiance;
    return true;
}

static bool EvaluateSkyLutCached(
    const AtmosphereSettingsV1& s,const Float3& cameraPosition,
    const Float3& viewDirection,const Float3& sunDirection,
    std::uint32_t sampleCount,Float3& output,CpuSkyTexelCache* cache) noexcept {
    if (!Validate(s) || !Finite3(cameraPosition) ||
        sampleCount==0u || sampleCount>128u)
        return false;
    Float3 view{};
    Float3 sun{};
    if (!Normalize(viewDirection,view) ||
        !Normalize(sunDirection,sun))
        return false;

    const float radius=Length(cameraPosition);
    if (!Finite(radius) ||
        radius<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        radius>s.atmosphereRadiusMeters+kGroundHitEpsilonMeters)
        return false;

    AtmosphereBoundaryHit boundary{};
    if (!DistanceToNearestAtmosphereBoundary(
            s,cameraPosition,view,boundary))
        return false;
    // Ground is an optical boundary, not a black void. For very short
    // segments skip volume integration but still evaluate reflected Sun.
    const float cosine=(std::clamp)(
        Dot(sun,view),-1.0f,1.0f);
    const float rayleighPhase=RayleighPhase(cosine);
    const float miePhase=
        CornetteShanksMiePhase(s.miePhaseG,cosine);
    const float thickness=
        s.atmosphereRadiusMeters-s.planetRadiusMeters;
    const float sunLutU=(std::clamp)(
        0.5f+0.5f*sun[1],0.0f,1.0f);

    Float3 radiance{};
    Float3 throughput{1.0f,1.0f,1.0f};
    const float inverseSamples=
        1.0f/static_cast<float>(sampleCount);

    for (std::uint32_t i=0;
         i<sampleCount && boundary.distanceMeters>kGroundHitEpsilonMeters;++i) {
        const float s0=static_cast<float>(i)*inverseSamples;
        const float s1=static_cast<float>(i+1u)*inverseSamples;
        const float t0=boundary.distanceMeters*s0*s0;
        const float t1=boundary.distanceMeters*s1*s1;
        const float dt=t1-t0;
        const float t=t0+0.3f*dt;
        if (!Finite(dt) || dt<=0.0f || !Finite(t))
            return false;

        const Float3 point=AddScaled(cameraPosition,view,t);
        const float pointRadius=Length(point);
        if (!Finite(pointRadius)) return false;
        const float altitude=(std::max)(
            0.0f,pointRadius-s.planetRadiusMeters);

        Float3 rayleigh{};
        Float3 mie{};
        Float3 extinction{};
        if (!MediumComponents(
                s,altitude,rayleigh,mie,extinction))
            return false;

        Float3 sunTransmittance{};
        float transU=0.0f,transV=0.0f;
        if (AtmosphereTransmittanceRayToLutUvV1(
                s,point,sun,transU,transV)) {
            if (!SampleCpuTransmittanceLut(
                    s,transU,transV,sunTransmittance,cache))
                return false;
        }

        Float3 psiMs{};
        const float multipleV=(std::clamp)(
            altitude/thickness,0.0f,1.0f);
        if (!SampleCpuMultipleScatteringLut(
                s,sunLutU,multipleV,psiMs,cache))
            return false;

        for (std::size_t channel=0;channel<3;++channel) {
            const float scattering=
                rayleigh[channel]+mie[channel];
            const float singleSource=
                sunTransmittance[channel]*
                (rayleigh[channel]*rayleighPhase+
                 mie[channel]*miePhase);
            const float source=
                singleSource+psiMs[channel]*scattering;
            const float segmentT=
                std::exp(-extinction[channel]*dt);
            if (!Finite(source) || source<0.0f ||
                !Finite(segmentT))
                return false;
            const float integrated=
                extinction[channel]>1.0e-12f
                    ? source/extinction[channel]*
                      (1.0f-segmentT)
                    : source*dt;
            radiance[channel]+=
                throughput[channel]*integrated;
            throughput[channel]*=segmentT;
            if (!Finite(radiance[channel]) ||
                !Finite(throughput[channel]))
                return false;
        }
    }

    if (boundary.ground) {
        const Float3 point=AddScaled(cameraPosition,view,boundary.distanceMeters);
        Float3 normal{};
        if(!Normalize(point,normal))return false;
        const float cosineSun=(std::max)(0.0f,Dot(normal,sun));
        if(cosineSun>0.0f) {
            // Project to the physical sphere; avoids a rounded hit lying
            // slightly inside it. Unit-Sun Lambertian boundary radiance.
            const Float3 surface{normal[0]*s.planetRadiusMeters,
                normal[1]*s.planetRadiusMeters,normal[2]*s.planetRadiusMeters};
            Float3 solar{};
            float u=0,v=0;
            if(AtmosphereTransmittanceRayToLutUvV1(s,surface,sun,u,v) &&
               !SampleCpuTransmittanceLut(s,u,v,solar,cache))return false;
            for(int ch=0;ch<3;++ch)
                radiance[ch]+=throughput[ch]*s.groundAlbedo[ch]*kInvPi*cosineSun*solar[ch];
        }
    }
    output=radiance;
    return true;
}


bool EvaluateAtmosphereSkyRadianceLutApproxV1(const AtmosphereSettingsV1& s,
    const Float3& camera,const Float3& view,const Float3& sun,
    std::uint32_t samples,Float3& output) noexcept {
    return EvaluateSkyLutCached(s,camera,view,sun,samples,output,nullptr);
}
bool EvaluateAtmosphereSkyBatchLutV1(const AtmosphereSettingsV1& s,
    const Float3& camera,const Float3& sun,std::span<const Float3> directions,
    std::span<Float3> output) noexcept {
    if(directions.size()!=output.size()||directions.size()>4096)return false;
    CpuSkyTexelCache cache{};
    for(std::size_t i=0;i<directions.size();++i)
        if(!EvaluateSkyLutCached(s,camera,directions[i],sun,8,output[i],&cache))return false;
    return true;
}

bool EvaluateAtmosphereSunDiskLuminanceV1(
    const AtmosphereSettingsV1& s,const SunLightV1& sun,
    const Float3& cameraPosition,const Float3& viewDirection,
    Float3& output) noexcept {
    if (!Validate(s) || !Validate(sun) ||
        !Finite3(cameraPosition))
        return false;
    Float3 view{};
    Float3 sunDirection{};
    if (!Normalize(viewDirection,view) ||
        !Normalize(sun.directional.directionToLight,sunDirection))
        return false;

    Float3 next{};
    if (!sun.enabled || sun.directional.illuminanceLux<=0.0f) {
        output=next;
        return true;
    }

    const float angularRadius=
        0.5f*sun.angularDiameterRadians;
    const float diskCos=std::cos(angularRadius);
    if (Dot(view,sunDirection)<diskCos) {
        output=next;
        return true;
    }

    Float3 transmittance{};
    if (!EvaluateAtmosphereTransmittanceToSpaceV1(
            s,cameraPosition,sunDirection,
            kAtmosphereTransmittanceSamplesV1,
            transmittance))
        return false;

    const float sinRadius=std::sin(angularRadius);
    const float projectedSolidAngle=
        kPi*sinRadius*sinRadius;
    if (!Finite(projectedSolidAngle) ||
        projectedSolidAngle<=1.0e-12f)
        return false;

    for (std::size_t channel=0;channel<3;++channel) {
        next[channel]=
            sun.directional.color[channel]*
            sun.directional.illuminanceLux*
            transmittance[channel]/
            projectedSolidAngle;
        if (!Finite(next[channel]) || next[channel]<0.0f)
            return false;
    }
    output=next;
    return true;
}

bool EvaluateAtmosphereDiffuseCubeV1(const AtmosphereSettingsV1& s,
    const SunLightV1& sun,float altitude,std::array<Float3,6>& output,bool cachedLut) noexcept {
    if(!Validate(s)||!Validate(sun)||!Finite(altitude)||altitude<0||
       altitude>=s.atmosphereRadiusMeters-s.planetRadiusMeters)return false;
    std::array<Float3,6> next{};
    if(!sun.enabled||sun.directional.illuminanceLux==0){output=next;return true;}
    constexpr unsigned count=64;
    std::array<double,6> weights{};
    std::array<std::array<double,3>,6> accum{};
    const Float3 camera{0,s.planetRadiusMeters+altitude,0};
    std::array<Float3,count> directions{},radiances{};
    for(unsigned i=0;i<count;++i){
        const float y=1.f-2.f*(float(i)+.5f)/float(count);
        const float phi=2*kPi*std::fmod(float(i)*kGoldenRatioConjugate,1.f);
        const float ring=std::sqrt((std::max)(0.f,1.f-y*y));
        directions[i]={ring*std::cos(phi),y,ring*std::sin(phi)};
    }
    if(cachedLut&&!EvaluateAtmosphereSkyBatchLutV1(s,camera,sun.directional.directionToLight,directions,radiances))return false;
    for(unsigned i=0;i<count;++i){
        const auto& dir=directions[i];auto& radiance=radiances[i];
        if(!cachedLut&&!EvaluateAtmosphereSkyRadianceV1(s,camera,dir,sun.directional.directionToLight,8,radiance))return false;
        for(unsigned face=0;face<6;++face){
            const double w=(std::max)(0.f,dir[face/2]*(face%2?-1.f:1.f));
            weights[face]+=w;
            for(unsigned k=0;k<3;++k)accum[face][k]+=w*double(radiance[k])*sun.directional.illuminanceLux*sun.directional.color[k];
        }
    }
    for(unsigned face=0;face<6;++face)for(unsigned k=0;k<3;++k){
        const double v=accum[face][k]/weights[face];
        if(!std::isfinite(v)||v<0||v>65504)return false;
        next[face][k]=float(v);
    }
    output=next;return true;
}

bool EvaluateAtmosphereBackgroundRadianceLutApproxV1(
    const AtmosphereSettingsV1& s,const SunLightV1& sun,
    const Float3& cameraPosition,const Float3& viewDirection,
    Float3& output) noexcept {
    if (!Validate(s) || !Validate(sun) ||
        !Finite3(cameraPosition))
        return false;
    Float3 view{};
    if (!Normalize(viewDirection,view))
        return false;

    const float cameraRadius=Length(cameraPosition);
    if (!Finite(cameraRadius) ||
        cameraRadius<s.planetRadiusMeters-kGroundHitEpsilonMeters ||
        cameraRadius>=s.atmosphereRadiusMeters)
        return false;

    Float3 next{};
    if (!sun.enabled || sun.directional.illuminanceLux<=0.0f) {
        output=next;
        return true;
    }

    float skyU=0.0f;
    float skyV=0.0f;
    if (!AtmosphereSkyViewRayToLutUvV1(
            s,cameraPosition,view,
            sun.directional.directionToLight,skyU,skyV))
        return false;

    const auto footprint=LutFootprint(
        skyU,skyV,
        kAtmosphereSkyViewLutWidthV1,
        kAtmosphereSkyViewLutHeightV1);
    const float altitude=(std::max)(
        0.0f,cameraRadius-s.planetRadiusMeters);

    const auto evaluateTexel=[&](
        std::uint32_t x,std::uint32_t y,Float3& value) noexcept {
        const float u=
            (static_cast<float>(x)+0.5f)/
            static_cast<float>(kAtmosphereSkyViewLutWidthV1);
        const float v=
            (static_cast<float>(y)+0.5f)/
            static_cast<float>(kAtmosphereSkyViewLutHeightV1);
        Float3 canonicalCamera{};
        Float3 canonicalView{};
        Float3 canonicalSun{};
        return AtmosphereSkyViewLutUvToRayV1(
                   s,altitude,sun.directional.directionToLight,
                   u,v,canonicalCamera,canonicalView,canonicalSun) &&
               EvaluateAtmosphereSkyRadianceLutApproxV1(
                   s,canonicalCamera,canonicalView,canonicalSun,
                   kAtmosphereSkyViewSamplesV1,value);
    };

    Float3 c00{},c10{},c01{},c11{};
    if (!evaluateTexel(footprint.x0,footprint.y0,c00) ||
        !evaluateTexel(footprint.x1,footprint.y0,c10) ||
        !evaluateTexel(footprint.x0,footprint.y1,c01) ||
        !evaluateTexel(footprint.x1,footprint.y1,c11))
        return false;
    const Float3 skyTransfer=Bilinear(
        c00,c10,c01,c11,footprint.tx,footprint.ty);

    Float3 disk{};
    Float3 sunDirection{};
    if (!Normalize(sun.directional.directionToLight,sunDirection))
        return false;
    const float angularRadius=0.5f*sun.angularDiameterRadians;
    if (angularRadius>0.0f &&
        Dot(view,sunDirection)>=std::cos(angularRadius)) {
        float transU=0.0f,transV=0.0f;
        Float3 transmittance{};
        if (AtmosphereTransmittanceRayToLutUvV1(
                s,cameraPosition,sunDirection,transU,transV)) {
            if (!SampleCpuTransmittanceLut(
                    s,transU,transV,transmittance))
                return false;
            const float sinRadius=std::sin(angularRadius);
            const float projectedSolidAngle=
                kPi*sinRadius*sinRadius;
            if (!Finite(projectedSolidAngle) ||
                projectedSolidAngle<=1.0e-12f)
                return false;
            for (std::size_t channel=0;channel<3;++channel)
                disk[channel]=
                    sun.directional.color[channel]*
                    sun.directional.illuminanceLux*
                    transmittance[channel]/
                    projectedSolidAngle;
        }
    }

    for (std::size_t channel=0;channel<3;++channel) {
        next[channel]=
            skyTransfer[channel]*
                sun.directional.color[channel]*
                sun.directional.illuminanceLux+
            disk[channel];
        if (!Finite(next[channel]) || next[channel]<0.0f)
            return false;
    }
    output=next;
    return true;
}

bool Validate(const SceneAtmosphereV1& atmosphere) noexcept {
    return Validate(atmosphere.settings) &&
           std::isfinite(atmosphere.worldGroundY);
}

bool AtmosphereDensityAtAltitudeV1(
    const AtmosphereSettingsV1& s,float altitude,
    AtmosphereDensityV1& output) noexcept {
    if (!Validate(s) || !Finite(altitude) || altitude < 0.0f)
        return false;

    AtmosphereDensityV1 next{};
    const float thickness=s.atmosphereRadiusMeters-s.planetRadiusMeters;
    if (altitude <= thickness) {
        next.rayleigh=std::exp(-altitude/s.rayleighScaleHeightMeters);
        next.mie=std::exp(-altitude/s.mieScaleHeightMeters);
        const float ozoneDistance=
            std::abs(altitude-s.ozoneCenterHeightMeters);
        next.ozone=(std::max)(
            0.0f,1.0f-ozoneDistance/s.ozoneHalfWidthMeters);
    }
    if (!Finite(next.rayleigh) || !Finite(next.mie) ||
        !Finite(next.ozone))
        return false;
    output=next;
    return true;
}

bool DistanceToAtmosphereBoundaryV1(
    const AtmosphereSettingsV1& s,const Float3& position,
    const Float3& direction,float& outputDistance) noexcept {
    if (!Validate(s) || !Finite3(position)) return false;
    Float3 unit{};
    if (!Normalize(direction,unit)) return false;
    RaySphereHit hit{};
    if (!RaySphere(position,unit,s.atmosphereRadiusMeters,hit) ||
        hit.farT <= 0.0f)
        return false;

    const float distance=
        hit.nearT > kGroundHitEpsilonMeters ? hit.nearT : hit.farT;
    if (!Finite(distance) || distance <= 0.0f) return false;
    outputDistance=distance;
    return true;
}

bool EvaluateAtmosphereTransmittanceToSpaceV1(
    const AtmosphereSettingsV1& s,const Float3& position,
    const Float3& direction,std::uint32_t sampleCount,
    Float3& output) noexcept {
    if (!Validate(s) || !Finite3(position) ||
        sampleCount==0u || sampleCount>4096u)
        return false;
    Float3 unit{};
    if (!Normalize(direction,unit)) return false;

    const float radius=Length(position);
    if (!Finite(radius) ||
        radius < s.planetRadiusMeters-kGroundHitEpsilonMeters)
        return false;

    RaySphereHit atmosphereHit{};
    if (!RaySphere(position,unit,s.atmosphereRadiusMeters,atmosphereHit) ||
        atmosphereHit.farT <= kGroundHitEpsilonMeters) {
        // No forward atmosphere segment: already outside and looking away.
        output={1.0f,1.0f,1.0f};
        return true;
    }

    float startT=0.0f;
    if (radius > s.atmosphereRadiusMeters)
        startT=(std::max)(0.0f,atmosphereHit.nearT);
    const float endT=atmosphereHit.farT;
    if (!(endT > startT) || !Finite(startT) || !Finite(endT)) {
        output={1.0f,1.0f,1.0f};
        return true;
    }

    // Any positive solid-planet intersection before atmospheric exit blocks
    // sunlight/visibility to space completely.
    RaySphereHit groundHit{};
    if (RaySphere(position,unit,s.planetRadiusMeters,groundHit)) {
        const float groundT=
            groundHit.nearT > kGroundHitEpsilonMeters
                ? groundHit.nearT
                : (groundHit.farT > kGroundHitEpsilonMeters
                    ? groundHit.farT : -1.0f);
        if (groundT > startT+kGroundHitEpsilonMeters &&
            groundT < endT-kGroundHitEpsilonMeters) {
            output={0.0f,0.0f,0.0f};
            return true;
        }
    }

    const float step=(endT-startT)/static_cast<float>(sampleCount);
    if (!Finite(step) || step <= 0.0f) return false;

    Float3 opticalDepth{0.0f,0.0f,0.0f};
    for (std::uint32_t i=0;i<sampleCount;++i) {
        const float t=startT+(static_cast<float>(i)+0.5f)*step;
        const Float3 point=AddScaled(position,unit,t);
        const float pointRadius=Length(point);
        if (!Finite(pointRadius)) return false;
        const float altitude=(std::max)(
            0.0f,pointRadius-s.planetRadiusMeters);
        AtmosphereDensityV1 density{};
        if (!AtmosphereDensityAtAltitudeV1(s,altitude,density))
            return false;
        for (std::size_t channel=0;channel<3;++channel) {
            const float extinction=
                s.rayleighScatteringPerMeter[channel]*density.rayleigh +
                s.mieExtinctionPerMeter[channel]*density.mie +
                s.ozoneAbsorptionPerMeter[channel]*density.ozone;
            opticalDepth[channel]+=extinction*step;
            if (!Finite(opticalDepth[channel])) return false;
        }
    }

    Float3 next{};
    for (std::size_t channel=0;channel<3;++channel) {
        next[channel]=std::exp(-opticalDepth[channel]);
        if (!Finite(next[channel])) return false;
        next[channel]=(std::clamp)(next[channel],0.0f,1.0f);
    }
    output=next;
    return true;
}

bool ClipAtmosphereRaySegmentV1(const AtmosphereSettingsV1& s,
    const Float3& origin,const Float3& direction,double distance,
    AtmosphereRaySegmentV1& output) noexcept {
    if(!Validate(s)||!Finite3(origin)||!Finite3(direction)||!std::isfinite(distance)||distance<0)
        return false;
    const double n=std::hypot(double(direction[0]),double(direction[1]),double(direction[2]));
    const double radius=std::hypot(double(origin[0]),double(origin[1]),double(origin[2]));
    if(n<=1.e-12||radius<s.planetRadiusMeters-kGroundHitEpsilonMeters)return false;
    const std::array<double,3> d{direction[0]/n,direction[1]/n,direction[2]/n};
    const double b=double(origin[0])*d[0]+double(origin[1])*d[1]+double(origin[2])*d[2];
    // Cross-product impact parameter avoids subtracting two planet-scale
    // squared lengths near grazing directions. Stable quadratic roots.
    const double impact=std::hypot(double(origin[1])*d[2]-double(origin[2])*d[1],
        double(origin[2])*d[0]-double(origin[0])*d[2],
        double(origin[0])*d[1]-double(origin[1])*d[0]);
    const auto roots=[&](double R,double& a,double& z){
        const double discriminant=(R-impact)*(R+impact);
        if(discriminant<0||!std::isfinite(discriminant))return false;
        const double root=std::sqrt(discriminant),q=-b-std::copysign(root,b);
        const double c=(radius-R)*(radius+R);
        if(q==0){a=z=-b;return std::isfinite(a);}
        a=q;z=c/q;if(a>z)std::swap(a,z);
        return std::isfinite(a)&&std::isfinite(z);
    };
    AtmosphereRaySegmentV1 result{};
    double a,z;
    if(distance==0||!roots(s.atmosphereRadiusMeters,a,z)){
        output=result;return true;
    }
    a=(std::max)(0.,a);z=(std::min)(distance,z);
    if(z<=a){output=result;return true;}
    double nearGround,farGround;
    if(roots(s.planetRadiusMeters,nearGround,farGround)){
        if(radius<=s.planetRadiusMeters+kGroundHitEpsilonMeters&&b<0&&nearGround<=kGroundHitEpsilonMeters){
            result.groundClipped=true;output=result;return true;
        }
        if(nearGround>=a&&nearGround<z){z=nearGround;result.groundClipped=true;}
        // A tolerated origin slightly inside solid ground, looking out.
        if(radius<s.planetRadiusMeters&&farGround>a)a=farGround;
    }
    if(z>a){result.beginMeters=a;result.endMeters=z;result.participating=true;}
    output=result;return true;
}

bool EvaluateAerialPerspectiveSegmentV1(
    const AtmosphereSettingsV1& s,
    const Float3& camera,
    const Float3& viewDirection,
    float distanceMeters,
    const Float3& sunDirectionToLight,
    std::uint32_t sampleCount,
    Float3& outputTransmittance,
    Float3& outputUnitSunInscatter) noexcept {
    if (!Validate(s) || !Finite3(camera) ||
        !Finite(distanceMeters) || distanceMeters<0.0f ||
        sampleCount==0u || sampleCount>128u)
        return false;
    Float3 view{},sun{};
    if (!Normalize(viewDirection,view) ||
        !Normalize(sunDirectionToLight,sun))
        return false;
    const float cameraRadius=Length(camera);
    if (!Finite(cameraRadius) ||
        cameraRadius<s.planetRadiusMeters-kGroundHitEpsilonMeters)
        return false;

    Float3 transmittance{1.0f,1.0f,1.0f};
    Float3 inscatter{};
    if (distanceMeters==0.0f) {
        outputTransmittance=transmittance;
        outputUnitSunInscatter=inscatter;
        return true;
    }

    double startDistance=0;
    float marchDistance=0;
    const bool outer=cameraRadius>=s.atmosphereRadiusMeters-kGroundHitEpsilonMeters;
    if(outer){
        AtmosphereRaySegmentV1 segment{};
        if(!ClipAtmosphereRaySegmentV1(s,camera,view,distanceMeters,segment))return false;
        if(!segment.participating){outputTransmittance=transmittance;outputUnitSunInscatter=inscatter;return true;}
        startDistance=segment.beginMeters;
        marchDistance=static_cast<float>(segment.endMeters-segment.beginMeters);
    }else{
        // Preserve the accepted interior reference quadrature.
        AtmosphereBoundaryHit boundary{};
        if (!DistanceToNearestAtmosphereBoundary(s,camera,view,boundary))return false;
        marchDistance=(std::min)(distanceMeters,boundary.distanceMeters);
    }
    if (!Finite(marchDistance) || marchDistance<0.0f)return false;

    const float cosine=(std::clamp)(Dot(view,sun),-1.0f,1.0f);
    const float rayleighPhase=RayleighPhase(cosine);
    const float miePhase=CornetteShanksMiePhase(s.miePhaseG,cosine);
    const float step=marchDistance/static_cast<float>(sampleCount);
    for (std::uint32_t i=0;i<sampleCount;++i) {
        const float t=(static_cast<float>(i)+0.5f)*step;
        Float3 point{};
        if(outer){
            for(unsigned c=0;c<3;++c)
                point[c]=static_cast<float>(double(camera[c])+double(view[c])*(startDistance+t));
        }else point=AddScaled(camera,view,t);
        const float pointRadius=Length(point);
        if (!Finite(pointRadius)) return false;
        const float altitude=(std::max)(
            0.0f,pointRadius-s.planetRadiusMeters);
        Float3 rayleigh{},mie{},extinction{};
        if (!MediumComponents(
                s,altitude,rayleigh,mie,extinction))
            return false;

        // The same ground-occluded, spectrally attenuated Sun oracle used in
        // H3.1/H3.5A. Sixteen Sun samples per view sample is a deliberately
        // bounded single-scattering reference, not a full multi-order LUT.
        Float3 solar{};
        if (!EvaluateAtmosphereTransmittanceToSpaceV1(
                s,point,sun,16u,solar))
            return false;
        for (std::size_t c=0;c<3;++c) {
            const float source=solar[c]*(
                rayleigh[c]*rayleighPhase+mie[c]*miePhase);
            const float segmentT=std::exp(-extinction[c]*step);
            if (!Finite(source) || source<0.0f ||
                !Finite(segmentT) || segmentT<0.0f ||
                segmentT>1.0f)
                return false;
            const float integrated=extinction[c]>1.0e-12f
                ? (source/extinction[c])*(1.0f-segmentT)
                : source*step;
            inscatter[c]+=transmittance[c]*integrated;
            transmittance[c]*=segmentT;
            if (!Finite(inscatter[c]) || inscatter[c]<0.0f ||
                !Finite(transmittance[c]) || transmittance[c]<0.0f ||
                transmittance[c]>1.0f)
                return false;
        }
    }
    outputTransmittance=transmittance;
    outputUnitSunInscatter=inscatter;
    return true;
}

bool EvaluateLocalAerialPreviewV1(
    const AtmosphereSettingsV1& settings,
    const SunLightV1& sun,
    float cameraAltitudeMeters,
    LocalAerialPreviewV1& output) noexcept {
    if (!Validate(settings) || !Validate(sun) ||
        !Finite(cameraAltitudeMeters) ||
        cameraAltitudeMeters<0.0f ||
        cameraAltitudeMeters>=
            settings.atmosphereRadiusMeters-settings.planetRadiusMeters)
        return false;

    // The local model samples horizontal medium attenuation and in-scatter
    // over a representative 1000-m path. Curvature/altitude affect this
    // physical reference; the prototype GPU preview applies an effective
    // homogeneous coefficient at arbitrary (view-space) surface distances.
    constexpr float kReferenceMeters=1000.0f;
    const Float3 position{0.0f,
        settings.planetRadiusMeters+cameraAltitudeMeters,0.0f};
    const Float3 horizontalView{1.0f,0.0f,0.0f};
    Float3 transmittance{},unitInscatter{};
    if (!EvaluateAerialPerspectiveSegmentV1(
            settings,position,horizontalView,kReferenceMeters,
            sun.directional.directionToLight,32u,
            transmittance,unitInscatter))
        return false;

    LocalAerialPreviewV1 next{};
    float opticalDepth=0.0f;
    for (std::size_t channel=0;channel<3;++channel) {
        const float t=(std::clamp)(
            transmittance[channel],1.0e-8f,1.0f);
        opticalDepth+=-std::log(t);
        const float alpha=1.0f-t;
        // During night no direct Sun source is present, but a physical
        // atmosphere still extinguishes existing surface illumination.
        next.sourceRadiance[channel]=sun.enabled
            ? (alpha>1.0e-8f
                ? unitInscatter[channel]/alpha : 0.0f)*
                sun.directional.color[channel]*
                sun.directional.illuminanceLux
            : 0.0f;
        if (!Finite(next.sourceRadiance[channel]) ||
            next.sourceRadiance[channel]<0.0f)
            return false;
    }
    next.extinctionPerMeter=opticalDepth/
        (3.0f*kReferenceMeters);
    if (!Finite(next.extinctionPerMeter) ||
        next.extinctionPerMeter<0.0f)
        return false;
    output=next;
    return true;
}

bool ResolveAtmosphereCameraAltitudeV1(
    const SceneAtmosphereV1& atmosphere,
    float cameraWorldY,
    float& outputAltitudeMeters) noexcept {
    if (!Validate(atmosphere) || !Finite(cameraWorldY))
        return false;
    const auto& settings=atmosphere.settings;
    const float requested=cameraWorldY-atmosphere.worldGroundY;
    const float thickness=settings.atmosphereRadiusMeters-
        settings.planetRadiusMeters;
    if (!Finite(requested) || !Finite(thickness) || thickness<=1.0f)
        return false;
    // The outer boundary must stay strictly inside even after planet-radius
    // floating-point rounding. Keep a modest one-metre safety clearance
    // for Earth-scale settings and scale it down for tiny test planets.
    const float radiusSafeTop=std::nextafter(
        settings.atmosphereRadiusMeters,settings.planetRadiusMeters)-
        settings.planetRadiusMeters;
    const float clearance=(std::min)(1.0f,thickness*0.25f);
    const float upper=(std::max)(0.0f,
        (std::min)(radiusSafeTop,thickness-clearance));
    outputAltitudeMeters=(std::clamp)(requested,0.0f,upper);
    return true;
}

bool AttenuateSceneSunAtCameraAltitudeV1(
    const SceneLightingV1& lighting,
    const SceneAtmosphereV1& atmosphere,
    float cameraAltitudeMeters,
    SceneLightingV1& output) noexcept {
    if (!Validate(lighting) || !Validate(atmosphere) ||
        !Finite(cameraAltitudeMeters))
        return false;
    SceneLightingV1 next=lighting;
    if (atmosphere.enabled && lighting.sun.enabled) {
        const auto& settings=atmosphere.settings;
        const float thickness=settings.atmosphereRadiusMeters-
            settings.planetRadiusMeters;
        if (cameraAltitudeMeters<0.0f || cameraAltitudeMeters>=thickness)
            return false;
        const Float3 origin{0.0f,
            settings.planetRadiusMeters+cameraAltitudeMeters,0.0f};
        Float3 sunlightTransmittance{};
        if (!EvaluateAtmosphereTransmittanceToSpaceV1(
                settings,origin,lighting.sun.directional.directionToLight,
                kAtmosphereTransmittanceSamplesV1,sunlightTransmittance))
            return false;
        for (std::size_t channel=0;channel<3;++channel) {
            next.sun.directional.color[channel]*=
                sunlightTransmittance[channel];
        }
        if (!Validate(next)) return false;
    }
    output=next;
    return true;
}

} // namespace black::horizon
