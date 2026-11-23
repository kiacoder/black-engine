#pragma once

// Horizon One H3.4B: real HDR atmosphere background composite.
// Vertex COLOR carries an unnormalized world-space view ray.
// b9 = authoritative Scene Sun, b10 = atmosphere/view,
// t11 = H3.2 transmittance, t13 = H3.4A sky-view transfer.
// Output is linear scene radiance; exposure/tone mapping remains downstream.

namespace black::horizon::shaders {

inline constexpr char kAtmosphereBackgroundPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirectionToLight;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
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
Texture2D<float4> skyViewLut : register(t13);
SamplerState skyViewSampler : register(s13);

static const float PI=3.14159265358979323846;
static const float BOUNDARY_EPS=2.0;
static const float HALF_MAX=65504.0;

float2 raySphere(float3 origin,float3 direction,float radius) {
    float b=dot(origin,direction);
    float c=dot(origin,origin)-radius*radius;
    float disc=b*b-c;
    if (disc<0.0) return float2(1e30,-1e30);
    float root=sqrt(max(0.0,disc));
    return float2(-b-root,-b+root);
}
float toSubUv(float u,float resolution) {
    return (saturate(u)*(resolution-1.0)+0.5)/resolution;
}
bool skyUv(float3 view,float3 sun,out float2 uv) {
    float bottom=radiiScaleHeights.x;
    float viewHeight=bottom+reserved.x;
    if (viewHeight<bottom || viewHeight>=radiiScaleHeights.y) {
        uv=0.0; return false;
    }
    float horizonLength=sqrt(max(
        0.0,viewHeight*viewHeight-bottom*bottom));
    float cosBeta=clamp(horizonLength/viewHeight,0.0,1.0);
    float beta=acos(cosBeta);
    float zenithHorizonAngle=PI-beta;
    if (beta<=1e-6 || zenithHorizonAngle<=1e-6) {
        uv=0.0; return false;
    }

    float viewZenithCos=clamp(view.y,-1.0,1.0);
    float viewZenithAngle=acos(viewZenithCos);
    float3 origin=float3(0.0,viewHeight,0.0);
    float2 groundHit=raySphere(origin,view,bottom);
    bool ground=
        (groundHit.x>BOUNDARY_EPS && groundHit.y>=groundHit.x) ||
        (viewHeight<=bottom+BOUNDARY_EPS && view.y<0.0);

    float unitV=0.0;
    if (!ground) {
        float coord=clamp(
            viewZenithAngle/zenithHorizonAngle,0.0,1.0);
        coord=1.0-coord;
        coord=sqrt(max(0.0,coord));
        coord=1.0-coord;
        unitV=0.5*coord;
    } else {
        float coord=clamp(
            (viewZenithAngle-zenithHorizonAngle)/beta,
            0.0,1.0);
        unitV=0.5+0.5*sqrt(max(0.0,coord));
    }

    float2 viewHorizontal=view.xz;
    float2 sunHorizontal=sun.xz;
    float viewLen=length(viewHorizontal);
    float sunLen=length(sunHorizontal);
    float lightViewCos=1.0;
    if (viewLen>1e-6 && sunLen>1e-6)
        lightViewCos=clamp(
            dot(viewHorizontal/viewLen,sunHorizontal/sunLen),
            -1.0,1.0);
    float unitU=sqrt(clamp(-0.5*lightViewCos+0.5,0.0,1.0));
    uv=float2(toSubUv(unitU,192.0),toSubUv(unitV,108.0));
    return true;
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
    float gd=-1.0;
    if (groundHit.x>BOUNDARY_EPS) gd=groundHit.x;
    else if (r<=bottom+BOUNDARY_EPS &&
             dot(position,direction)<0.0) gd=0.0;
    if (gd>=0.0 && gd<d-BOUNDARY_EPS) {
        uv=0.0; return false;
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

float4 PSMain(PixelInput input) : SV_TARGET {
    if (sceneLightingParameters.x<=0.5)
        return float4(0.0,0.0,0.0,1.0);

    float3 view=normalize(input.color);
    float3 sun=normalize(sceneDirectionToLight.xyz);
    float2 suv;
    if (!skyUv(view,sun,suv))
        return float4(0.0,0.0,0.0,1.0);

    float3 radiance=
        max(0.0,skyViewLut.SampleLevel(
            skyViewSampler,suv,0.0).rgb)*
        sceneColorAndLux.rgb*sceneColorAndLux.w;

    float angularRadius=0.5*sceneLightingParameters.y;
    if (angularRadius>0.0 &&
        dot(view,sun)>=cos(angularRadius)) {
        float3 camera=float3(
            0.0,radiiScaleHeights.x+reserved.x,0.0);
        float2 tuv;
        if (transmittanceUv(camera,sun,tuv)) {
            float3 trans=saturate(
                transmittanceLut.SampleLevel(
                    transmittanceSampler,tuv,0.0).rgb);
            float sinRadius=sin(angularRadius);
            float projectedSolidAngle=PI*sinRadius*sinRadius;
            if (projectedSolidAngle>1e-12)
                radiance+=sceneColorAndLux.rgb*
                    sceneColorAndLux.w*trans/
                    projectedSolidAngle;
        }
    }

    // RGBA16F scene storage ceiling. Production pre-exposure is a later
    // color-management milestone; never emit INF into the current target.
    return float4(
        min(max(radiance,0.0),HALF_MAX),
        suv.x+2.0*suv.y);
}
)BH";

inline constexpr char kAtmosphereBackgroundPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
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
layout(set=0,binding=13) uniform sampler2D skyViewLut;

const float PI=3.14159265358979323846;
const float BOUNDARY_EPS=2.0;
const float HALF_MAX=65504.0;

vec2 raySphere(vec3 origin,vec3 direction,float radius) {
    float b=dot(origin,direction);
    float c=dot(origin,origin)-radius*radius;
    float disc=b*b-c;
    if (disc<0.0) return vec2(1e30,-1e30);
    float root=sqrt(max(0.0,disc));
    return vec2(-b-root,-b+root);
}
float toSubUv(float u,float resolution) {
    return (clamp(u,0.0,1.0)*(resolution-1.0)+0.5)/resolution;
}
bool skyUv(vec3 view,vec3 sun,out vec2 uv) {
    float bottom=atmosphere.radiiScaleHeights.x;
    float viewHeight=bottom+atmosphere.reserved.x;
    if (viewHeight<bottom ||
        viewHeight>=atmosphere.radiiScaleHeights.y) {
        uv=vec2(0.0); return false;
    }
    float horizonLength=sqrt(max(
        0.0,viewHeight*viewHeight-bottom*bottom));
    float cosBeta=clamp(horizonLength/viewHeight,0.0,1.0);
    float beta=acos(cosBeta);
    float zenithHorizonAngle=PI-beta;
    if (beta<=1e-6 || zenithHorizonAngle<=1e-6) {
        uv=vec2(0.0); return false;
    }

    float viewZenithCos=clamp(view.y,-1.0,1.0);
    float viewZenithAngle=acos(viewZenithCos);
    vec3 origin=vec3(0.0,viewHeight,0.0);
    vec2 groundHit=raySphere(origin,view,bottom);
    bool ground=
        (groundHit.x>BOUNDARY_EPS && groundHit.y>=groundHit.x) ||
        (viewHeight<=bottom+BOUNDARY_EPS && view.y<0.0);

    float unitV=0.0;
    if (!ground) {
        float coord=clamp(
            viewZenithAngle/zenithHorizonAngle,0.0,1.0);
        coord=1.0-coord;
        coord=sqrt(max(0.0,coord));
        coord=1.0-coord;
        unitV=0.5*coord;
    } else {
        float coord=clamp(
            (viewZenithAngle-zenithHorizonAngle)/beta,
            0.0,1.0);
        unitV=0.5+0.5*sqrt(max(0.0,coord));
    }

    vec2 viewHorizontal=view.xz;
    vec2 sunHorizontal=sun.xz;
    float viewLen=length(viewHorizontal);
    float sunLen=length(sunHorizontal);
    float lightViewCos=1.0;
    if (viewLen>1e-6 && sunLen>1e-6)
        lightViewCos=clamp(
            dot(viewHorizontal/viewLen,sunHorizontal/sunLen),
            -1.0,1.0);
    float unitU=sqrt(clamp(-0.5*lightViewCos+0.5,0.0,1.0));
    uv=vec2(toSubUv(unitU,192.0),toSubUv(unitV,108.0));
    return true;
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
    float gd=-1.0;
    if (groundHit.x>BOUNDARY_EPS) gd=groundHit.x;
    else if (r<=bottom+BOUNDARY_EPS &&
             dot(position,direction)<0.0) gd=0.0;
    if (gd>=0.0 && gd<d-BOUNDARY_EPS) {
        uv=vec2(0.0); return false;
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

void main() {
    if (sceneLighting.parameters.x<=0.5) {
        outColor=vec4(0.0,0.0,0.0,1.0);
        return;
    }

    vec3 view=normalize(fragColor);
    vec3 sun=normalize(sceneLighting.directionToLight.xyz);
    vec2 suv;
    if (!skyUv(view,sun,suv)) {
        outColor=vec4(0.0,0.0,0.0,1.0);
        return;
    }

    vec3 radiance=max(
        vec3(0.0),textureLod(skyViewLut,suv,0.0).rgb)*
        sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w;

    float angularRadius=0.5*sceneLighting.parameters.y;
    if (angularRadius>0.0 &&
        dot(view,sun)>=cos(angularRadius)) {
        vec3 camera=vec3(
            0.0,
            atmosphere.radiiScaleHeights.x+atmosphere.reserved.x,
            0.0);
        vec2 tuv;
        if (transmittanceUv(camera,sun,tuv)) {
            vec3 trans=clamp(
                textureLod(transmittanceLut,tuv,0.0).rgb,
                0.0,1.0);
            float sinRadius=sin(angularRadius);
            float projectedSolidAngle=PI*sinRadius*sinRadius;
            if (projectedSolidAngle>1e-12)
                radiance+=sceneLighting.colorAndLux.rgb*
                    sceneLighting.colorAndLux.w*trans/
                    projectedSolidAngle;
        }
    }

    outColor=vec4(
        min(max(radiance,vec3(0.0)),vec3(HALF_MAX)),1.0);
}
)BH";

} // namespace black::horizon::shaders
