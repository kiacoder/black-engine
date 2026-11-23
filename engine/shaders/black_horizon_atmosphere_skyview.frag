#version 450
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
    float viewHeight=bottom+atmosphere.reserved.x;
    float horizonLength=sqrt(max(
        0.0,viewHeight*viewHeight-bottom*bottom));
    float cosBeta=clamp(horizonLength/viewHeight,0.0,1.0);
    float beta=acos(cosBeta);
    float zenithHorizonAngle=PI-beta;

    float viewZenithCos=1.0;
    if (unitV<0.5) {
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
    if (!nearestBoundary(
            origin,viewDirection,boundaryDistance,hitGround) ||
        boundaryDistance<=BOUNDARY_EPS) {
        outColor=vec4(0.0,0.0,0.0,1.0);
        return;
    }

    float mu=clamp(dot(sunDirection,viewDirection),-1.0,1.0);
    float phaseR=rayleighPhase(mu);
    float phaseM=miePhase(mu);

    vec3 radiance=vec3(0.0);
    vec3 throughput=vec3(1.0);
    for (int i=0;i<30;++i) {
        float s0=float(i)/30.0;
        float s1=float(i+1)/30.0;
        float t0=boundaryDistance*s0*s0;
        float t1=boundaryDistance*s1*s1;
        float dt=t1-t0;
        float t=t0+0.3*dt;
        vec3 p=origin+viewDirection*t;
        float altitude=max(0.0,length(p)-bottom);

        vec3 rayleigh;
        vec3 mie;
        vec3 extinction;
        mediumComponents(altitude,rayleigh,mie,extinction);
        vec3 sunT=sunTransmittance(p,sunDirection);
        vec3 psi=multipleScattering(altitude,sunZenithCos);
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
    outColor=vec4(max(radiance,vec3(0.0)),1.0);
}
