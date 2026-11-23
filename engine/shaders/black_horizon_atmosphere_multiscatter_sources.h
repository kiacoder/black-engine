#pragma once

// Horizon One H3.3 / BH-040: approximate isotropic multiple scattering.
// Consumes H3.2 transmittance at t11/set0,binding11 and atmosphere
// parameters at b10/set0,binding10. Output is Psi_ms in linear RGB.

namespace black::horizon::shaders {

inline constexpr char kAtmosphereMultipleScatteringPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer AtmosphereV1 : register(b10) {
    float4 radiiScaleHeights;
    float4 rayleighScattering;
    float4 mieScatteringPhase;
    float4 mieExtinction;
    float4 ozoneAbsorption;
    float4 ozoneLayer;
    float4 groundAlbedo;
    float4 reserved;
};
Texture2D<float4> transmittanceLut : register(t11);
SamplerState transmittanceSampler : register(s11);

static const float PI=3.14159265358979323846;
static const float INV_PI=1.0/PI;
static const float INV_4PI=1.0/(4.0*PI);
static const float GOLDEN=0.6180339887498948482;
static const float BOUNDARY_EPS=2.0;

float2 raySphere(float3 origin,float3 direction,float radius) {
    float b=dot(origin,direction);
    float c=dot(origin,origin)-radius*radius;
    float disc=b*b-c;
    if (disc<0.0) return float2(1e30,-1e30);
    float root=sqrt(max(0.0,disc));
    return float2(-b-root,-b+root);
}

bool nearestBoundary(
    float3 origin,float3 direction,out float distance,out bool ground) {
    float bottom=radiiScaleHeights.x;
    float top=radiiScaleHeights.y;
    float2 topHit=raySphere(origin,direction,top);
    if (topHit.y<=BOUNDARY_EPS) {
        distance=0.0; ground=false; return false;
    }
    distance=topHit.y;
    ground=false;
    float2 groundHit=raySphere(origin,direction,bottom);
    float gd=-1.0;
    if (groundHit.x>BOUNDARY_EPS) gd=groundHit.x;
    if (gd>=0.0 && gd<distance-BOUNDARY_EPS) {
        distance=gd; ground=true;
    }
    return true;
}

float3 fibonacciDirection(int index,int count) {
    float n=float(count);
    float y=1.0-2.0*(float(index)+0.5)/n;
    float radial=sqrt(max(0.0,1.0-y*y));
    float phase=2.0*PI*frac(float(index)*GOLDEN);
    return float3(radial*cos(phase),y,radial*sin(phase));
}

float ozoneDensity(float altitude) {
    return max(0.0,1.0-abs(altitude-ozoneLayer.x)/ozoneLayer.y);
}

void mediumCoefficients(
    float altitude,out float3 scattering,out float3 extinction) {
    float rayleigh=exp(-altitude/radiiScaleHeights.z);
    float mie=exp(-altitude/radiiScaleHeights.w);
    float ozone=ozoneDensity(altitude);
    scattering=
        rayleighScattering.xyz*rayleigh +
        mieScatteringPhase.xyz*mie;
    extinction=
        rayleighScattering.xyz*rayleigh +
        mieExtinction.xyz*mie +
        ozoneAbsorption.xyz*ozone;
}

bool transmittanceUv(
    float3 position,float3 direction,out float2 uv) {
    float bottom=radiiScaleHeights.x;
    float top=radiiScaleHeights.y;
    float r=length(position);
    float H=sqrt(max(0.0,top*top-bottom*bottom));
    float rho=sqrt(max(0.0,r*r-bottom*bottom));
    float2 topHit=raySphere(position,direction,top);
    if (topHit.y<=BOUNDARY_EPS) { uv=0.0; return false; }
    float d=topHit.y;

    float2 groundHit=raySphere(position,direction,bottom);
    if (groundHit.x>BOUNDARY_EPS &&
        groundHit.x<d-BOUNDARY_EPS) {
        uv=0.0;
        return false;
    }

    float dMin=top-r;
    float dMax=rho+H;
    float denom=dMax-dMin;
    if (denom<=0.0 || H<=0.0) { uv=0.0; return false; }
    uv=float2(
        saturate((d-dMin)/denom),
        saturate(rho/H));
    return true;
}

float3 sampleSunTransmittance(float3 position,float3 sunDirection) {
    float2 uv;
    if (!transmittanceUv(position,sunDirection,uv))
        return 0.0;
    return saturate(
        transmittanceLut.SampleLevel(
            transmittanceSampler,uv,0.0).rgb);
}

float4 PSMain(PixelInput input) : SV_TARGET {
    const int DIRECTION_COUNT=64;
    const int RAY_SAMPLE_COUNT=20;

    float u=saturate(input.position.x/32.0);
    float v=saturate(input.position.y/32.0);
    float bottom=radiiScaleHeights.x;
    float top=radiiScaleHeights.y;
    float altitude=v*(top-bottom);
    float3 origin=float3(0.0,bottom+altitude,0.0);
    float sunCos=clamp(2.0*u-1.0,-1.0,1.0);
    float3 sunDirection=float3(
        sqrt(max(0.0,1.0-sunCos*sunCos)),sunCos,0.0);

    float3 l2=0.0;
    float3 fms=0.0;

    [loop]
    for (int directionIndex=0;
         directionIndex<DIRECTION_COUNT;++directionIndex) {
        float3 rayDirection=
            fibonacciDirection(directionIndex,DIRECTION_COUNT);
        float boundaryDistance=0.0;
        bool hitGround=false;
        if (!nearestBoundary(
                origin,rayDirection,boundaryDistance,hitGround))
            continue;

        float3 raySecondOrder=0.0;
        float3 rayTransfer=0.0;
        float3 viewT=1.0;

        if (boundaryDistance>BOUNDARY_EPS) {
            float step=boundaryDistance/float(RAY_SAMPLE_COUNT);
            [loop]
            for (int sampleIndex=0;
                 sampleIndex<RAY_SAMPLE_COUNT;++sampleIndex) {
                float t=(float(sampleIndex)+0.5)*step;
                float3 p=origin+rayDirection*t;
                float sampleAltitude=max(0.0,length(p)-bottom);
                float3 scattering;
                float3 extinction;
                mediumCoefficients(
                    sampleAltitude,scattering,extinction);
                float3 sunT=sampleSunTransmittance(p,sunDirection);
                float3 segmentT=exp(-extinction*step);
                float3 safeExt=max(extinction,1e-12);
                float3 segmentScatter=
                    scattering/safeExt*(1.0-segmentT);
                float3 incoming=viewT*segmentScatter;
                rayTransfer+=incoming;
                raySecondOrder+=incoming*sunT*INV_4PI;
                viewT*=segmentT;
            }
        }

        if (hitGround) {
            float3 groundPoint=
                origin+rayDirection*boundaryDistance;
            float3 groundNormal=normalize(groundPoint);
            float nDotSun=max(0.0,dot(groundNormal,sunDirection));
            if (nDotSun>0.0) {
                float3 groundSunT=
                    sampleSunTransmittance(groundPoint,sunDirection);
                float3 groundRadiance=
                    groundAlbedo.xyz*INV_PI*nDotSun*groundSunT;
                raySecondOrder+=viewT*groundRadiance;
            }
        }

        l2+=raySecondOrder/float(DIRECTION_COUNT);
        fms+=rayTransfer/float(DIRECTION_COUNT);
    }

    float3 denominator=max(1.0-min(fms,0.999),0.001);
    float3 psi=max(0.0,l2/denominator);
    return float4(psi,1.0);
}
)BH";

inline constexpr char kAtmosphereMultipleScatteringPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=10,std140) uniform AtmosphereV1 {
    vec4 radiiScaleHeights;
    vec4 rayleighScattering;
    vec4 mieScatteringPhase;
    vec4 mieExtinction;
    vec4 ozoneAbsorption;
    vec4 ozoneLayer;
    vec4 groundAlbedo;
    vec4 reserved;
} atmosphere;
layout(set=0,binding=11) uniform sampler2D transmittanceLut;

const float PI=3.14159265358979323846;
const float INV_PI=1.0/PI;
const float INV_4PI=1.0/(4.0*PI);
const float GOLDEN=0.6180339887498948482;
const float BOUNDARY_EPS=2.0;

vec2 raySphere(vec3 origin,vec3 direction,float radius) {
    float b=dot(origin,direction);
    float c=dot(origin,origin)-radius*radius;
    float disc=b*b-c;
    if (disc<0.0) return vec2(1e30,-1e30);
    float root=sqrt(max(0.0,disc));
    return vec2(-b-root,-b+root);
}

bool nearestBoundary(
    vec3 origin,vec3 direction,out float distance,out bool ground) {
    float bottom=atmosphere.radiiScaleHeights.x;
    float top=atmosphere.radiiScaleHeights.y;
    vec2 topHit=raySphere(origin,direction,top);
    if (topHit.y<=BOUNDARY_EPS) {
        distance=0.0; ground=false; return false;
    }
    distance=topHit.y;
    ground=false;
    vec2 groundHit=raySphere(origin,direction,bottom);
    float gd=-1.0;
    if (groundHit.x>BOUNDARY_EPS) gd=groundHit.x;
    if (gd>=0.0 && gd<distance-BOUNDARY_EPS) {
        distance=gd; ground=true;
    }
    return true;
}

vec3 fibonacciDirection(int index,int count) {
    float n=float(count);
    float y=1.0-2.0*(float(index)+0.5)/n;
    float radial=sqrt(max(0.0,1.0-y*y));
    float phase=2.0*PI*fract(float(index)*GOLDEN);
    return vec3(radial*cos(phase),y,radial*sin(phase));
}

float ozoneDensity(float altitude) {
    return max(
        0.0,
        1.0-abs(altitude-atmosphere.ozoneLayer.x)/
            atmosphere.ozoneLayer.y);
}

void mediumCoefficients(
    float altitude,out vec3 scattering,out vec3 extinction) {
    float rayleigh=exp(
        -altitude/atmosphere.radiiScaleHeights.z);
    float mie=exp(-altitude/atmosphere.radiiScaleHeights.w);
    float ozone=ozoneDensity(altitude);
    scattering=
        atmosphere.rayleighScattering.xyz*rayleigh +
        atmosphere.mieScatteringPhase.xyz*mie;
    extinction=
        atmosphere.rayleighScattering.xyz*rayleigh +
        atmosphere.mieExtinction.xyz*mie +
        atmosphere.ozoneAbsorption.xyz*ozone;
}

bool transmittanceUv(
    vec3 position,vec3 direction,out vec2 uv) {
    float bottom=atmosphere.radiiScaleHeights.x;
    float top=atmosphere.radiiScaleHeights.y;
    float r=length(position);
    float H=sqrt(max(0.0,top*top-bottom*bottom));
    float rho=sqrt(max(0.0,r*r-bottom*bottom));
    vec2 topHit=raySphere(position,direction,top);
    if (topHit.y<=BOUNDARY_EPS) { uv=vec2(0.0); return false; }
    float d=topHit.y;

    vec2 groundHit=raySphere(position,direction,bottom);
    if (groundHit.x>BOUNDARY_EPS &&
        groundHit.x<d-BOUNDARY_EPS) {
        uv=vec2(0.0);
        return false;
    }

    float dMin=top-r;
    float dMax=rho+H;
    float denom=dMax-dMin;
    if (denom<=0.0 || H<=0.0) { uv=vec2(0.0); return false; }
    uv=vec2(
        clamp((d-dMin)/denom,0.0,1.0),
        clamp(rho/H,0.0,1.0));
    return true;
}

vec3 sampleSunTransmittance(vec3 position,vec3 sunDirection) {
    vec2 uv;
    if (!transmittanceUv(position,sunDirection,uv))
        return vec3(0.0);
    return clamp(textureLod(transmittanceLut,uv,0.0).rgb,0.0,1.0);
}

void main() {
    const int DIRECTION_COUNT=64;
    const int RAY_SAMPLE_COUNT=20;

    float u=clamp(gl_FragCoord.x/32.0,0.0,1.0);
    float v=clamp(gl_FragCoord.y/32.0,0.0,1.0);
    float bottom=atmosphere.radiiScaleHeights.x;
    float top=atmosphere.radiiScaleHeights.y;
    float altitude=v*(top-bottom);
    vec3 origin=vec3(0.0,bottom+altitude,0.0);
    float sunCos=clamp(2.0*u-1.0,-1.0,1.0);
    vec3 sunDirection=vec3(
        sqrt(max(0.0,1.0-sunCos*sunCos)),sunCos,0.0);

    vec3 l2=vec3(0.0);
    vec3 fms=vec3(0.0);

    for (int directionIndex=0;
         directionIndex<DIRECTION_COUNT;++directionIndex) {
        vec3 rayDirection=
            fibonacciDirection(directionIndex,DIRECTION_COUNT);
        float boundaryDistance=0.0;
        bool hitGround=false;
        if (!nearestBoundary(
                origin,rayDirection,boundaryDistance,hitGround))
            continue;

        vec3 raySecondOrder=vec3(0.0);
        vec3 rayTransfer=vec3(0.0);
        vec3 viewT=vec3(1.0);

        if (boundaryDistance>BOUNDARY_EPS) {
            float step=boundaryDistance/float(RAY_SAMPLE_COUNT);
            for (int sampleIndex=0;
                 sampleIndex<RAY_SAMPLE_COUNT;++sampleIndex) {
                float t=(float(sampleIndex)+0.5)*step;
                vec3 p=origin+rayDirection*t;
                float sampleAltitude=max(0.0,length(p)-bottom);
                vec3 scattering;
                vec3 extinction;
                mediumCoefficients(
                    sampleAltitude,scattering,extinction);
                vec3 sunT=sampleSunTransmittance(p,sunDirection);
                vec3 segmentT=exp(-extinction*step);
                vec3 safeExt=max(extinction,vec3(1e-12));
                vec3 segmentScatter=
                    scattering/safeExt*(vec3(1.0)-segmentT);
                vec3 incoming=viewT*segmentScatter;
                rayTransfer+=incoming;
                raySecondOrder+=incoming*sunT*INV_4PI;
                viewT*=segmentT;
            }
        }

        if (hitGround) {
            vec3 groundPoint=
                origin+rayDirection*boundaryDistance;
            vec3 groundNormal=normalize(groundPoint);
            float nDotSun=max(0.0,dot(groundNormal,sunDirection));
            if (nDotSun>0.0) {
                vec3 groundSunT=
                    sampleSunTransmittance(groundPoint,sunDirection);
                vec3 groundRadiance=
                    atmosphere.groundAlbedo.xyz*
                    INV_PI*nDotSun*groundSunT;
                raySecondOrder+=viewT*groundRadiance;
            }
        }

        l2+=raySecondOrder/float(DIRECTION_COUNT);
        fms+=rayTransfer/float(DIRECTION_COUNT);
    }

    vec3 denominator=max(
        vec3(1.0)-min(fms,vec3(0.999)),vec3(0.001));
    vec3 psi=max(vec3(0.0),l2/denominator);
    outColor=vec4(psi,1.0);
}
)BH";

} // namespace black::horizon::shaders
