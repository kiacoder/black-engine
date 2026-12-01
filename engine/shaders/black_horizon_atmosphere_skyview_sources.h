#pragma once

// Horizon One H3.4 / BH-040: sky-view transfer LUT.
// Consumes the authoritative Scene Sun at b9/set0,binding9,
// atmosphere/view state at b10, H3.2 transmittance at t11 and
// H3.3 multiple scattering at t12. Output is unit-Sun linear radiance
// transfer; visible Sun disk is composited separately.

namespace black::horizon::shaders {

inline constexpr char kAtmosphereSkyViewPixelHlsl[] = R"BH(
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
Texture2D<float4> multipleScatteringLut : register(t12);
SamplerState multipleScatteringSampler : register(s12);

static const float PI=3.14159265358979323846;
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
    float radius=length(origin);
    float gd=-1.0;
    if (groundHit.x>BOUNDARY_EPS) gd=groundHit.x;
    else if (radius<=bottom+BOUNDARY_EPS &&
             dot(origin,direction)<0.0) gd=0.0;
    if (gd>=0.0 && gd<distance-BOUNDARY_EPS) {
        distance=gd; ground=true;
    }
    return true;
}
float ozoneDensity(float altitude) {
    return max(0.0,1.0-abs(altitude-ozoneLayer.x)/ozoneLayer.y);
}
void mediumComponents(
    float altitude,
    out float3 rayleigh,out float3 mie,out float3 extinction) {
    float r=exp(-altitude/radiiScaleHeights.z);
    float m=exp(-altitude/radiiScaleHeights.w);
    float o=ozoneDensity(altitude);
    rayleigh=rayleighScattering.xyz*r;
    mie=mieScatteringPhase.xyz*m;
    extinction=
        rayleigh+mieExtinction.xyz*m+ozoneAbsorption.xyz*o;
}
float rayleighPhase(float mu) {
    mu=clamp(mu,-1.0,1.0);
    return 3.0*(1.0+mu*mu)/(16.0*PI);
}
float miePhase(float mu) {
    mu=clamp(mu,-1.0,1.0);
    float g=mieScatteringPhase.w;
    float base=max(1e-6,1.0+g*g-2.0*g*mu);
    float norm=3.0/(8.0*PI)*(1.0-g*g)/(2.0+g*g);
    return norm*(1.0+mu*mu)/pow(base,1.5);
}
float fromSubUvToUnit(float u,float resolution) {
    return saturate(
        (u-0.5/resolution)*(resolution/(resolution-1.0)));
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
float3 sunTransmittance(float3 position,float3 sunDirection) {
    float2 uv;
    if (!transmittanceUv(position,sunDirection,uv))
        return 0.0;
    return saturate(
        transmittanceLut.SampleLevel(
            transmittanceSampler,uv,0.0).rgb);
}
float3 multipleScattering(float altitude,float sunZenithCos) {
    float2 uv=float2(
        saturate(0.5+0.5*sunZenithCos),
        saturate(altitude/
            (radiiScaleHeights.y-radiiScaleHeights.x)));
    return max(
        0.0,
        multipleScatteringLut.SampleLevel(
            multipleScatteringSampler,uv,0.0).rgb);
}

float4 PSMain(PixelInput input) : SV_TARGET {
    if (sceneLightingParameters.x<=0.5)
        return float4(0.0,0.0,0.0,1.0);

    float3 authoredSun=normalize(sceneDirectionToLight.xyz);
    float sunZenithCos=clamp(authoredSun.y,-1.0,1.0);
    float sunZenithSin=sqrt(max(0.0,1.0-sunZenithCos*sunZenithCos));
    float3 sunDirection=float3(sunZenithSin,sunZenithCos,0.0);

    float2 uv=float2(
        input.position.x/192.0,
        input.position.y/108.0);
    float unitU=fromSubUvToUnit(uv.x,192.0);
    float unitV=fromSubUvToUnit(uv.y,108.0);

    float bottom=radiiScaleHeights.x;
    float top=radiiScaleHeights.y;
    bool orbital=ozoneLayer.z>0.0;
    float viewHeight=bottom+(orbital?ozoneLayer.z:reserved.x);
    float horizonLength=sqrt(max(
        0.0,viewHeight*viewHeight-bottom*bottom));
    float cosBeta=clamp(horizonLength/viewHeight,0.0,1.0);
    float beta=acos(cosBeta);
    float zenithHorizonAngle=PI-beta;

    float viewZenithCos=1.0;
    if(orbital){
        float q=unitV<0.5?1.0-2.0*unitV:2.0*unitV-1.0;
        float impact=unitV<0.5?bottom+(top-bottom)*q*q:bottom*(1.0-q*q);
        float ratio=impact/viewHeight;
        viewZenithCos=-sqrt(max(0.0,(1.0-ratio)*(1.0+ratio)));
    }else if (unitV<0.5) {
        float coord=2.0*unitV;
        coord=1.0-coord;
        coord*=coord;
        coord=1.0-coord;
        viewZenithCos=cos(zenithHorizonAngle*coord);
    } else {
        float coord=2.0*unitV-1.0;
        coord*=coord;
        viewZenithCos=cos(zenithHorizonAngle+beta*coord);
    }
    viewZenithCos=clamp(viewZenithCos,-1.0,1.0);
    float xCoord=unitU*unitU;
    float lightViewCos=clamp(1.0-2.0*xCoord,-1.0,1.0);
    float viewZenithSin=sqrt(max(0.0,1.0-viewZenithCos*viewZenithCos));
    float lightViewSin=sqrt(max(0.0,1.0-lightViewCos*lightViewCos));
    float3 viewDirection=float3(
        viewZenithSin*lightViewCos,
        viewZenithCos,
        viewZenithSin*lightViewSin);
    float3 origin=float3(0.0,viewHeight,0.0);

    float boundaryDistance=0.0;
    bool hitGround=false;
    float entry=0.0,closest=0.0;
    if(orbital){
        float topRadius=radiiScaleHeights.y;
        float q=unitV<0.5?1.0-2.0*unitV:2.0*unitV-1.0;
        float impact=unitV<0.5?bottom+(topRadius-bottom)*q*q:bottom*(1.0-q*q);
        closest=-viewHeight*viewDirection.y;
        float halfChord=sqrt(max(0.0,(topRadius-impact)*(topRadius+impact)));
        entry=max(0.0,closest-halfChord);
        hitGround=unitV>=0.5;
        boundaryDistance=hitGround?closest-sqrt(max(0.0,(bottom-impact)*(bottom+impact))):closest+halfChord;
    }else {
    if (!nearestBoundary(
            origin,viewDirection,boundaryDistance,hitGround))
        return float4(0.0,0.0,0.0,1.0);
    }

    float mu=clamp(dot(sunDirection,viewDirection),-1.0,1.0);
    float phaseR=rayleighPhase(mu);
    float phaseM=miePhase(mu);

    float3 radiance=0.0;
    float3 throughput=1.0;
    int steps=orbital&&!hitGround?60:30;
    [loop]
    for (int i=0;i<steps && boundaryDistance-entry>BOUNDARY_EPS;++i) {
        float s0=float(i)/30.0;
        float s1=float(i+1)/30.0;
        float t0=boundaryDistance*s0*s0;
        float t1=boundaryDistance*s1*s1;
        if(orbital){
            // More samples near closest approach or the dense surface.
            if(i<30){
                float end=hitGround?boundaryDistance:closest;
                t0=end-(end-entry)*(1.0-s0)*(1.0-s0);
                t1=end-(end-entry)*(1.0-s1)*(1.0-s1);
            }else{
                s0-=1.0;s1-=1.0;
                t0=closest+(boundaryDistance-closest)*s0*s0;
                t1=closest+(boundaryDistance-closest)*s1*s1;
            }
        }
        float dt=t1-t0;
        if(orbital&&dt<=0.0)continue;
        float t=t0+(orbital?0.5:0.3)*dt;
        float3 p=origin+viewDirection*t;
        float altitude=max(0.0,length(p)-bottom);

        float3 rayleigh;
        float3 mie;
        float3 extinction;
        mediumComponents(altitude,rayleigh,mie,extinction);
        float3 sunT=sunTransmittance(p,sunDirection);
        float3 psi=multipleScattering(altitude,orbital?dot(normalize(p),sunDirection):sunZenithCos);
        float3 source=
            sunT*(rayleigh*phaseR+mie*phaseM)+
            psi*(rayleigh+mie);

        float3 segmentT=exp(-extinction*dt);
        float3 safeExt=max(extinction,1e-12);
        float3 integrated=
            source/safeExt*(1.0-segmentT);
        radiance+=throughput*integrated;
        throughput*=segmentT;
    }
    if(hitGround) {
        float3 n=normalize(origin+viewDirection*boundaryDistance);
        float nDotSun=max(0.0,dot(n,sunDirection));
        if(nDotSun>0.0)
            radiance+=throughput*groundAlbedo.rgb*(nDotSun/PI)*
                sunTransmittance(n*bottom,sunDirection);
    }
    return float4(max(radiance,0.0),1.0);
}
)BH";

inline constexpr char kAtmosphereSkyViewPixelGlsl[] = R"BH(#version 450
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
layout(set=0,binding=12) uniform sampler2D multipleScatteringLut;

const float PI=3.14159265358979323846;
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
    float radius=length(origin);
    float gd=-1.0;
    if (groundHit.x>BOUNDARY_EPS) gd=groundHit.x;
    else if (radius<=bottom+BOUNDARY_EPS &&
             dot(origin,direction)<0.0) gd=0.0;
    if (gd>=0.0 && gd<distance-BOUNDARY_EPS) {
        distance=gd; ground=true;
    }
    return true;
}
float ozoneDensity(float altitude) {
    return max(
        0.0,
        1.0-abs(altitude-atmosphere.ozoneLayer.x)/
            atmosphere.ozoneLayer.y);
}
void mediumComponents(
    float altitude,
    out vec3 rayleigh,out vec3 mie,out vec3 extinction) {
    float r=exp(-altitude/atmosphere.radiiScaleHeights.z);
    float m=exp(-altitude/atmosphere.radiiScaleHeights.w);
    float o=ozoneDensity(altitude);
    rayleigh=atmosphere.rayleighScattering.xyz*r;
    mie=atmosphere.mieScatteringPhase.xyz*m;
    extinction=
        rayleigh+atmosphere.mieExtinction.xyz*m+
        atmosphere.ozoneAbsorption.xyz*o;
}
float rayleighPhase(float mu) {
    mu=clamp(mu,-1.0,1.0);
    return 3.0*(1.0+mu*mu)/(16.0*PI);
}
float miePhase(float mu) {
    mu=clamp(mu,-1.0,1.0);
    float g=atmosphere.mieScatteringPhase.w;
    float base=max(1e-6,1.0+g*g-2.0*g*mu);
    float norm=3.0/(8.0*PI)*(1.0-g*g)/(2.0+g*g);
    return norm*(1.0+mu*mu)/pow(base,1.5);
}
float fromSubUvToUnit(float u,float resolution) {
    return clamp(
        (u-0.5/resolution)*(resolution/(resolution-1.0)),
        0.0,1.0);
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
vec3 sunTransmittance(vec3 position,vec3 sunDirection) {
    vec2 uv;
    if (!transmittanceUv(position,sunDirection,uv))
        return vec3(0.0);
    return clamp(textureLod(transmittanceLut,uv,0.0).rgb,0.0,1.0);
}
vec3 multipleScattering(float altitude,float sunZenithCos) {
    vec2 uv=vec2(
        clamp(0.5+0.5*sunZenithCos,0.0,1.0),
        clamp(
            altitude/
            (atmosphere.radiiScaleHeights.y-
             atmosphere.radiiScaleHeights.x),
            0.0,1.0));
    return max(
        vec3(0.0),
        textureLod(multipleScatteringLut,uv,0.0).rgb);
}

void main() {
    if (sceneLighting.parameters.x<=0.5) {
        outColor=vec4(0.0,0.0,0.0,1.0);
        return;
    }

    vec3 authoredSun=normalize(sceneLighting.directionToLight.xyz);
    float sunZenithCos=clamp(authoredSun.y,-1.0,1.0);
    float sunZenithSin=sqrt(max(
        0.0,1.0-sunZenithCos*sunZenithCos));
    vec3 sunDirection=vec3(
        sunZenithSin,sunZenithCos,0.0);

    vec2 uv=gl_FragCoord.xy/vec2(192.0,108.0);
    float unitU=fromSubUvToUnit(uv.x,192.0);
    float unitV=fromSubUvToUnit(uv.y,108.0);

    float bottom=atmosphere.radiiScaleHeights.x;
    bool orbital=atmosphere.ozoneLayer.z>0.0;
    float viewHeight=bottom+(orbital?atmosphere.ozoneLayer.z:atmosphere.reserved.x);
    float horizonLength=sqrt(max(
        0.0,viewHeight*viewHeight-bottom*bottom));
    float cosBeta=clamp(horizonLength/viewHeight,0.0,1.0);
    float beta=acos(cosBeta);
    float zenithHorizonAngle=PI-beta;

    float viewZenithCos=1.0;
    if(orbital){
        // Separate limb and ground intervals. Concentrate texels at the
        // tangent to solid ground where optical density changes fastest.
        float top=atmosphere.radiiScaleHeights.y;
        float q=unitV<0.5?1.0-2.0*unitV:2.0*unitV-1.0;
        float impact=unitV<0.5?bottom+(top-bottom)*q*q:bottom*(1.0-q*q);
        float ratio=impact/viewHeight;
        viewZenithCos=-sqrt(max(0.0,(1.0-ratio)*(1.0+ratio)));
    }else if (unitV<0.5) {
        float coord=2.0*unitV;
        coord=1.0-coord;
        coord*=coord;
        coord=1.0-coord;
        viewZenithCos=cos(zenithHorizonAngle*coord);
    } else {
        float coord=2.0*unitV-1.0;
        coord*=coord;
        viewZenithCos=cos(zenithHorizonAngle+beta*coord);
    }
    viewZenithCos=clamp(viewZenithCos,-1.0,1.0);
    float xCoord=unitU*unitU;
    float lightViewCos=clamp(1.0-2.0*xCoord,-1.0,1.0);
    float viewZenithSin=sqrt(max(
        0.0,1.0-viewZenithCos*viewZenithCos));
    float lightViewSin=sqrt(max(
        0.0,1.0-lightViewCos*lightViewCos));
    vec3 viewDirection=vec3(
        viewZenithSin*lightViewCos,
        viewZenithCos,
        viewZenithSin*lightViewSin);
    vec3 origin=vec3(0.0,viewHeight,0.0);

    float boundaryDistance=0.0;
    bool hitGround=false;
    float entry=0.0,closest=0.0;
    if(orbital){
        float topRadius=atmosphere.radiiScaleHeights.y;
        float q=unitV<0.5?1.0-2.0*unitV:2.0*unitV-1.0;
        float impact=unitV<0.5?bottom+(topRadius-bottom)*q*q:bottom*(1.0-q*q);
        closest=-viewHeight*viewDirection.y;
        float halfChord=sqrt(max(0.0,(topRadius-impact)*(topRadius+impact)));
        entry=max(0.0,closest-halfChord);
        hitGround=unitV>=0.5;
        boundaryDistance=hitGround?closest-sqrt(max(0.0,(bottom-impact)*(bottom+impact))):closest+halfChord;
    }else {
    if (!nearestBoundary(
            origin,viewDirection,boundaryDistance,hitGround)) {
        outColor=vec4(0.0,0.0,0.0,1.0);
        return;
    }
    }

    float mu=clamp(dot(sunDirection,viewDirection),-1.0,1.0);
    float phaseR=rayleighPhase(mu);
    float phaseM=miePhase(mu);

    vec3 radiance=vec3(0.0);
    vec3 throughput=vec3(1.0);
    int steps=orbital&&!hitGround?60:30;

    for (int i=0;i<steps && boundaryDistance-entry>BOUNDARY_EPS;++i) {
        float s0=float(i)/30.0;
        float s1=float(i+1)/30.0;
        float t0=boundaryDistance*s0*s0;
        float t1=boundaryDistance*s1*s1;
        if(orbital){
            // More samples near closest approach or the dense surface.
            if(i<30){
                float end=hitGround?boundaryDistance:closest;
                t0=end-(end-entry)*(1.0-s0)*(1.0-s0);
                t1=end-(end-entry)*(1.0-s1)*(1.0-s1);
            }else{
                s0-=1.0;s1-=1.0;
                t0=closest+(boundaryDistance-closest)*s0*s0;
                t1=closest+(boundaryDistance-closest)*s1*s1;
            }
        }
        float dt=t1-t0;
        if(orbital&&dt<=0.0)continue;
        float t=t0+(orbital?0.5:0.3)*dt;
        vec3 p=origin+viewDirection*t;
        float altitude=max(0.0,length(p)-bottom);

        vec3 rayleigh;
        vec3 mie;
        vec3 extinction;
        mediumComponents(altitude,rayleigh,mie,extinction);
        vec3 sunT=sunTransmittance(p,sunDirection);
        vec3 psi=multipleScattering(altitude,orbital?dot(normalize(p),sunDirection):sunZenithCos);
        vec3 source=
            sunT*(rayleigh*phaseR+mie*phaseM)+
            psi*(rayleigh+mie);

        vec3 segmentT=exp(-extinction*dt);
        vec3 safeExt=max(extinction,vec3(1e-12));
        vec3 integrated=
            source/safeExt*(vec3(1.0)-segmentT);
        radiance+=throughput*integrated;
        throughput*=segmentT;
    }
    if(hitGround) {
        vec3 n=normalize(origin+viewDirection*boundaryDistance);
        float nDotSun=max(0.0,dot(n,sunDirection));
        if(nDotSun>0.0)
            radiance+=throughput*atmosphere.groundAlbedo.rgb*(nDotSun/PI)*
                sunTransmittance(n*bottom,sunDirection);
    }
    outColor=vec4(max(radiance,vec3(0.0)),1.0);
}
)BH";

} // namespace black::horizon::shaders
