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
bool orbitalUv(float3 view,float3 sun,out float2 uv) {
    float bottom=radiiScaleHeights.x,top=radiiScaleHeights.y;
    float r=bottom+ozoneLayer.z;
    float impact=r*length(view.xz);
    uv=float2(0.0,0.0);
    if(view.y>=0.0||impact>=top)return false;
    float unitV=impact>=bottom?
        0.5*(1.0-sqrt(clamp((impact-bottom)/(top-bottom),0.0,1.0))):
        0.5+0.5*sqrt(clamp(1.0-impact/bottom,0.0,1.0));
    // The two halves encode different solid-ground visibility. Clamp the
    // interpolation footprint to its own half to avoid surface leakage.
    float texV=toSubUv(unitV,108.0);
    texV=impact>=bottom?min(texV,53.5/108.0):max(texV,54.5/108.0);
    float l=length(view.xz)*length(sun.xz);
    float cosine=l>1e-6?clamp(dot(view.xz,sun.xz)/l,-1.0,1.0):1.0;
    uv=float2(toSubUv(sqrt(clamp(0.5-0.5*cosine,0.0,1.0)),192.0),texV);
    return true;
}
float3 orbitalSunT(float3 sun) {
    float bottom=radiiScaleHeights.x,top=radiiScaleHeights.y;
    float impact=(bottom+ozoneLayer.z)*length(sun.xz);
    if(sun.y>=0.0||impact>=top)return float3(1.0,1.0,1.0);
    if(impact<bottom)return float3(0.0,0.0,0.0);
    float halfChord=sqrt(max(0.0,(top-impact)*(top+impact)));
    float H=sqrt(max(0.0,(top-bottom)*(top+bottom)));
    float2 uv=float2(clamp(halfChord/H,0.0,1.0),1.0);
    return saturate(transmittanceLut.SampleLevel(transmittanceSampler,uv,0.0).rgb);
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


// H3.6A.1 sky-background cloud morphology and analytic fog performance pass.
// All parameters come from physically referenced atmosphere UBO reserved
// slots: x=camera altitude, y=fog density/m, z=height falloff/m,
// w=cloud coverage (0 disables each subsystem).

// H3.6B visual/throughput iteration: broad contiguous clouds with crisp
// clear-sky breaks. 2D weather map gates a six-step vertical cloud column;
// no expensive nested 3D eight-corner noise evaluation at every step.
// Integer-coordinate hash keeps cloud cells reproducible across shader
// compilers. The earlier float fract/dot hash differed at isolated cell
// boundaries and produced 20+ RGB differences on D3D12 versus Vulkan.
float hashCloud2(float2 p) {
    uint2 v=uint2(int2(p));
    uint h=(v.x*0x9e3779b1u)^(v.y*0x85ebca6bu);
    h^=h>>16;
    h*=0x7feb352du;
    h^=h>>15;
    h*=0x846ca68bu;
    h^=h>>16;
    return float(h&0x00ffffffu)*(1.0/16777216.0);
}
float noiseCloud2(float2 p) {
    float2 i=floor(p),f=frac(p);
    f=f*f*(3.0-2.0*f);
    return lerp(lerp(hashCloud2(i),hashCloud2(i+float2(1,0)),f.x),
                lerp(hashCloud2(i+float2(0,1)),hashCloud2(i+float2(1,1)),f.x),f.y);
}
float cloudWeatherMap(float2 p,float coverage) {
    float2 warp=float2(noiseCloud2(p*0.57+float2(7.1,3.2)),
                       noiseCloud2(p*0.57+float2(21.0,8.7)))-0.5;
    p+=warp*0.62;
    float broad=0.64*noiseCloud2(p)+
                0.36*noiseCloud2(p*2.3+float2(3.0,9.0));
    return smoothstep(0.59-coverage*0.12,
                      0.73-coverage*0.12,broad);
}
float3 weatherClouds(float3 base,float3 view,float3 sun) {
    if(reserved.w<=0.0 || view.y<=0.04) return base;
    float entry=max(0.0,(1700.0-reserved.x)/view.y);
    float exitT=min(52000.0,(3900.0-reserved.x)/view.y);
    if(exitT<=entry) return base;
    float mid=(entry+exitT)*0.5;
    float mask=cloudWeatherMap(view.xz*mid*0.00062,reserved.w);
    if(mask<=0.015) return base;
    float dt=(exitT-entry)/6.0;
    float transmission=1.0;
    [unroll] for(int i=0;i<6;++i) {
        float t=entry+(float(i)+0.5)*dt;
        float h=saturate((reserved.x+view.y*t-1700.0)/2200.0);
        float vertical=pow(max(0.0,sin(PI*h)),0.83);
        float2 sampleCoord=view.xz*t*0.00062;
        float detail=noiseCloud2(sampleCoord*3.1+float2(11.0,4.0));
        float density=mask*vertical*(0.55+0.45*detail);
        transmission*=exp(-min(20.0,density*dt*0.0010));
    }
    float facing=saturate(dot(view,sun));
    float day=saturate(0.12+sun.y*1.6);
    float3 cloudLight=base*(1.21+0.30*facing)+
        sceneColorAndLux.rgb*sceneColorAndLux.w*
        (0.025+0.075*day)*(0.65+0.35*facing);
    float alpha=saturate(1.0-transmission)*
        smoothstep(0.035,0.16,view.y);
    return lerp(base,max(cloudLight,0.0),alpha);
}
// Analytic integration of exponential density above ground, with constant
// sea-level density below the reference plane. No 12-step fog march.
float analyticFogDepth(float rayY,float distanceMeters) {
    float altitude=max(0.0,reserved.x);
    float k=reserved.z;
    float above=distanceMeters;
    if(rayY<0.0)
        above=min(distanceMeters,altitude/max(0.000001,-rayY));
    float beginDensity=exp(-k*altitude);
    float endDensity=exp(-k*max(0.0,altitude+rayY*above));
    float rate=k*rayY;
    float aboveIntegral=abs(rate)<0.000001
        ? above*beginDensity
        : (beginDensity-endDensity)/rate;
    return reserved.y*max(0.0,
        aboveIntegral+distanceMeters-above);
}
float3 weatherFog(float3 radiance,float3 view,float3 sun) {
    if(reserved.y<=0.0) return radiance;
    // The virtual horizon is far; steep downward views are visually near.
    // Preserve a smooth sky band and darken lower angles progressively
    // rather than painting the entire lower half a flat gray wall.
    float path=18000.0*(1.0-smoothstep(-0.12,0.36,view.y));
    if(path<=0.0) return radiance;
    float T=exp(-min(80.0,analyticFogDepth(view.y,path)));
    float3 horizonView=normalize(float3(view.x,max(view.y,0.025),view.z));
    float2 uv;
    if(!skyUv(horizonView,sun,uv)) return radiance;
    float3 horizon=max(0.0,skyViewLut.SampleLevel(
        skyViewSampler,uv,0.0).rgb)*
        sceneColorAndLux.rgb*sceneColorAndLux.w;
    float downward=saturate(-view.y);
    float lowerGradient=1.0-0.61*smoothstep(0.02,0.75,downward);
    float3 fogColor=horizon*float3(1.05,1.03,0.98)*lowerGradient;
    return radiance*T+fogColor*(1.0-T);
}

float4 PSMain(PixelInput input) : SV_TARGET {
    if (sceneLightingParameters.x<=0.5)
        return float4(0.0,0.0,0.0,1.0);

    float3 view=normalize(input.color);
    float3 sun=normalize(sceneDirectionToLight.xyz);
    if(ozoneLayer.z>0.0){
        float2 uv;
        float3 radiance=float3(0.0,0.0,0.0);
        if(orbitalUv(view,sun,uv))radiance=max(float3(0.0,0.0,0.0),skyViewLut.SampleLevel(skyViewSampler,uv,0.0).rgb);
        float angularRadius=0.5*sceneLightingParameters.y;
        if(angularRadius>0.0&&dot(view,sun)>=cos(angularRadius)){
            float sr=sin(angularRadius);
            radiance+=orbitalSunT(sun)/max(PI*sr*sr,1e-12);
        }
        radiance*=sceneColorAndLux.rgb*sceneColorAndLux.w;
        return float4(min(max(radiance,0.0),HALF_MAX),1.0);
    }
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

    radiance=weatherClouds(radiance,view,sun);
    radiance=weatherFog(radiance,view,sun);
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
bool orbitalUv(vec3 view,vec3 sun,out vec2 uv) {
    float bottom=atmosphere.radiiScaleHeights.x,top=atmosphere.radiiScaleHeights.y;
    float r=bottom+atmosphere.ozoneLayer.z;
    float impact=r*length(view.xz);
    uv=vec2(0.0,0.0);
    if(view.y>=0.0||impact>=top)return false;
    float unitV=impact>=bottom?
        0.5*(1.0-sqrt(clamp((impact-bottom)/(top-bottom),0.0,1.0))):
        0.5+0.5*sqrt(clamp(1.0-impact/bottom,0.0,1.0));
    // The two halves encode different solid-ground visibility. Clamp the
    // interpolation footprint to its own half to avoid surface leakage.
    float texV=toSubUv(unitV,108.0);
    texV=impact>=bottom?min(texV,53.5/108.0):max(texV,54.5/108.0);
    float l=length(view.xz)*length(sun.xz);
    float cosine=l>1e-6?clamp(dot(view.xz,sun.xz)/l,-1.0,1.0):1.0;
    uv=vec2(toSubUv(sqrt(clamp(0.5-0.5*cosine,0.0,1.0)),192.0),texV);
    return true;
}
vec3 orbitalSunT(vec3 sun) {
    float bottom=atmosphere.radiiScaleHeights.x,top=atmosphere.radiiScaleHeights.y;
    float impact=(bottom+atmosphere.ozoneLayer.z)*length(sun.xz);
    if(sun.y>=0.0||impact>=top)return vec3(1.0,1.0,1.0);
    if(impact<bottom)return vec3(0.0,0.0,0.0);
    float halfChord=sqrt(max(0.0,(top-impact)*(top+impact)));
    float H=sqrt(max(0.0,(top-bottom)*(top+bottom)));
    vec2 uv=vec2(clamp(halfChord/H,0.0,1.0),1.0);
    return clamp(textureLod(transmittanceLut,uv,0.0).rgb,0.0,1.0);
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


float hashCloud2(vec2 p) {
    uvec2 v=uvec2(ivec2(p));
    uint h=(v.x*0x9e3779b1u)^(v.y*0x85ebca6bu);
    h^=h>>16;
    h*=0x7feb352du;
    h^=h>>15;
    h*=0x846ca68bu;
    h^=h>>16;
    return float(h&0x00ffffffu)*(1.0/16777216.0);
}
float noiseCloud2(vec2 p) {
    vec2 i=floor(p),f=fract(p);
    f=f*f*(3.0-2.0*f);
    return mix(mix(hashCloud2(i),hashCloud2(i+vec2(1,0)),f.x),
               mix(hashCloud2(i+vec2(0,1)),hashCloud2(i+vec2(1,1)),f.x),f.y);
}
float cloudWeatherMap(vec2 p,float coverage) {
    vec2 warp=vec2(noiseCloud2(p*0.57+vec2(7.1,3.2)),
                   noiseCloud2(p*0.57+vec2(21.0,8.7)))-0.5;
    p+=warp*0.62;
    float broad=0.64*noiseCloud2(p)+
                0.36*noiseCloud2(p*2.3+vec2(3.0,9.0));
    return smoothstep(0.59-coverage*0.12,
                      0.73-coverage*0.12,broad);
}
vec3 weatherClouds(vec3 base,vec3 view,vec3 sun) {
    if(atmosphere.reserved.w<=0.0 || view.y<=0.04) return base;
    float entry=max(0.0,(1700.0-atmosphere.reserved.x)/view.y);
    float exitT=min(52000.0,(3900.0-atmosphere.reserved.x)/view.y);
    if(exitT<=entry) return base;
    float mid=(entry+exitT)*0.5;
    float mask=cloudWeatherMap(view.xz*mid*0.00062,atmosphere.reserved.w);
    if(mask<=0.015) return base;
    float dt=(exitT-entry)/6.0;
    float transmission=1.0;
    for(int i=0;i<6;++i) {
        float t=entry+(float(i)+0.5)*dt;
        float h=clamp((atmosphere.reserved.x+view.y*t-1700.0)/2200.0,0.0,1.0);
        float vertical=pow(max(0.0,sin(PI*h)),0.83);
        vec2 sampleCoord=view.xz*t*0.00062;
        float detail=noiseCloud2(sampleCoord*3.1+vec2(11.0,4.0));
        float density=mask*vertical*(0.55+0.45*detail);
        transmission*=exp(-min(20.0,density*dt*0.0010));
    }
    float facing=clamp(dot(view,sun),0.0,1.0);
    float day=clamp(0.12+sun.y*1.6,0.0,1.0);
    vec3 cloudLight=base*(1.21+0.30*facing)+
        sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w*
        (0.025+0.075*day)*(0.65+0.35*facing);
    float alpha=clamp(1.0-transmission,0.0,1.0)*
        smoothstep(0.035,0.16,view.y);
    return mix(base,max(cloudLight,vec3(0.0)),alpha);
}
float analyticFogDepth(float rayY,float distanceMeters) {
    float altitude=max(0.0,atmosphere.reserved.x);
    float k=atmosphere.reserved.z;
    float above=distanceMeters;
    if(rayY<0.0)
        above=min(distanceMeters,altitude/max(0.000001,-rayY));
    float beginDensity=exp(-k*altitude);
    float endDensity=exp(-k*max(0.0,altitude+rayY*above));
    float rate=k*rayY;
    float aboveIntegral=abs(rate)<0.000001
        ? above*beginDensity
        : (beginDensity-endDensity)/rate;
    return atmosphere.reserved.y*max(0.0,
        aboveIntegral+distanceMeters-above);
}
vec3 weatherFog(vec3 radiance,vec3 view,vec3 sun) {
    if(atmosphere.reserved.y<=0.0) return radiance;
    float path=18000.0*(1.0-smoothstep(-0.12,0.36,view.y));
    if(path<=0.0) return radiance;
    float T=exp(-min(80.0,analyticFogDepth(view.y,path)));
    vec3 horizonView=normalize(vec3(view.x,max(view.y,0.025),view.z));
    vec2 uv;
    if(!skyUv(horizonView,sun,uv)) return radiance;
    vec3 horizon=max(vec3(0.0),textureLod(skyViewLut,uv,0.0).rgb)*
        sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w;
    float downward=clamp(-view.y,0.0,1.0);
    float lowerGradient=1.0-0.61*smoothstep(0.02,0.75,downward);
    vec3 fogColor=horizon*vec3(1.05,1.03,0.98)*lowerGradient;
    return radiance*T+fogColor*(1.0-T);
}

void main() {
    if (sceneLighting.parameters.x<=0.5) {
        outColor=vec4(0.0,0.0,0.0,1.0);
        return;
    }

    vec3 view=normalize(fragColor);
    vec3 sun=normalize(sceneLighting.directionToLight.xyz);
    if(atmosphere.ozoneLayer.z>0.0){
        vec2 uv;
        vec3 radiance=vec3(0.0,0.0,0.0);
        if(orbitalUv(view,sun,uv))radiance=max(vec3(0.0,0.0,0.0),textureLod(skyViewLut,uv,0.0).rgb);
        float angularRadius=0.5*sceneLighting.parameters.y;
        if(angularRadius>0.0&&dot(view,sun)>=cos(angularRadius)){
            float sr=sin(angularRadius);
            radiance+=orbitalSunT(sun)/max(PI*sr*sr,1e-12);
        }
        radiance*=sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w;
        outColor=vec4(min(max(radiance,vec3(0.0)),vec3(HALF_MAX)),1.0);return;
    }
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

    radiance=weatherClouds(radiance,view,sun);
    radiance=weatherFog(radiance,view,sun);
    outColor=vec4(
        min(max(radiance,vec3(0.0)),vec3(HALF_MAX)),1.0);
}
)BH";

} // namespace black::horizon::shaders
