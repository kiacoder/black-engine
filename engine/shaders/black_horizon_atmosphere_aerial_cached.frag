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


layout(set=0,binding=3) uniform sampler2D sceneHdr;
layout(set=0,binding=7) uniform sampler2D sceneDepth;
layout(set=0,binding=5,std140) uniform Camera {
    vec4 fogDistance,fogSource,cameraForwardTan,cameraRightAspect,cameraUpSky;
} camera;

layout(set=0,binding=8) uniform sampler2D transportCache;
void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    vec2 uv=gl_FragCoord.xy/vec2(textureSize(sceneHdr,0));
    vec4 hdr=texelFetch(sceneHdr,pixel,0);
    float z=texelFetch(sceneDepth,pixel,0).r;

    // Sky already contains atmosphere. Only opaque scene coverage is treated.
    if(hdr.a<camera.cameraUpSky.w){outColor=vec4(hdr.rgb,1);return;}
    vec4 cachedT=texelFetch(transportCache,pixel,0);
    vec4 cachedS=texelFetch(transportCache,pixel+ivec2(textureSize(sceneHdr,0).x,0),0);
    // A mismatch falls through to the original 32-segment integration.
    // The key covers ray and atmospheric physics; depth is verified per pixel.
    if(cachedT.a==z&&cachedS.a==z&&z>=0.0&&z<=1.0&&!any(isnan(cachedT.rgb))&&!any(isinf(cachedT.rgb))&&!any(isnan(cachedS.rgb))&&!any(isinf(cachedS.rgb))){
        vec3 result=hdr.rgb*cachedT.rgb+cachedS.rgb*sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w;
        outColor=vec4(min(max(result,vec3(0)),vec3(65504)),1);return;
    }
    vec2 ndc=vec2(2*uv.x-1,1-2*uv.y);
    vec3 forward=camera.cameraForwardTan.xyz;
    vec3 ray=normalize(forward+camera.cameraRightAspect.xyz*(ndc.x*camera.cameraForwardTan.w*camera.cameraRightAspect.w)+
        camera.cameraUpSky.xyz*(ndc.y*camera.cameraForwardTan.w));
    float n=camera.fogDistance.y,f=camera.fogDistance.z;
    float distance=n*f/max(f-z*(f-n),0.00001)/max(dot(ray,forward),0.00001);
    float bottom=atmosphere.radiiScaleHeights.x,top=atmosphere.radiiScaleHeights.y;
    float altitude0=atmosphere.reserved.x;
    vec3 origin=vec3(0,bottom+altitude0,0);
    float boundary=0;bool ground=false;
    if(!nearestBoundary(origin,ray,boundary,ground)){outColor=vec4(hdr.rgb,1);return;}
    distance=min(distance,boundary);
    if(distance<=0){outColor=vec4(hdr.rgb,1);return;}
    vec3 sun=normalize(sceneLighting.directionToLight.xyz);
    float phaseR=rayleighPhase(dot(ray,sun)),phaseM=miePhase(dot(ray,sun));
    vec3 through=vec3(1,1,1),scatter=vec3(0,0,0);
    float ds=distance/32.0;
     for(int i=0;i<32;++i){
        float t=(float(i)+0.5)*ds;
        vec3 p=origin+ray*t;
        // Stable altitude difference, even on metre-scale local paths.
        float radial=length(p);
        float altitude=max(0.0,altitude0+t*(2.0*origin.y*ray.y+t)/max(1.0,radial+origin.y));
        vec3 r,m,extinction;
        mediumComponents(altitude,r,m,extinction);
        vec3 source=vec3(0,0,0);
        if(sceneLighting.parameters.x>0.5)source=sunTransmittance(p,sun)*(r*phaseR+m*phaseM)+
            multipleScattering(altitude,dot(p/max(1.0,radial),sun))*(r+m);
        vec3 tau=extinction*ds;
        vec3 segmentT=exp(-tau);
        vec3 weight;
        for(int c=0;c<3;++c)weight[c]=tau[c]<0.001?ds*(1.0-0.5*tau[c]+tau[c]*tau[c]/6.0):
            (1.0-segmentT[c])/max(extinction[c],1e-30);
        scatter+=through*source*weight;
        through*=segmentT;
    }
    vec3 result=hdr.rgb*through+scatter*sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w;
    outColor=vec4(min(max(result,vec3(0)),vec3(65504)),1);
}
