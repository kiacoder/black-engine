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
    vec4 fogHeight,fogSun,fogSunDirection;
    vec4 fogLayers[96];
} camera;

float heightIntegral(float h, float vy, float k, float lengthMeters) {
    if (lengthMeters<=0.0 || k<=0.0) return max(lengthMeters,0.0);
    float h1=h+vy*lengthMeters;
    if (h<=0.0 && h1<=0.0) return lengthMeters;
    float below=0.0;
    if (h<0.0) below=lengthMeters*(-h)/(h1-h);
    else if (h1<0.0) below=lengthMeters*(-h1)/(h-h1);
    float above=max(0.0,lengthMeters-below);
    float low=max(0.0,min(h,h1));
    float x=k*abs(vy)*above;
    float mean;
    if (x<0.01) mean=1.0-x*(0.5-x*(1.0/6.0-x/24.0));
    else mean=(1.0-exp(-x))/x;
    return below+above*exp(-k*low)*mean;
}
float jointFogTau(vec3 ray,float a,float b) {
    int count=min(32,int(camera.fogHeight.w));
    if(count<=0)return 0.0;
    if(count==1&&camera.fogLayers[2].w<=0.5){
        vec4 optical=camera.fogLayers[0];
        float start=max(a,optical.z),end=min(b,optical.w);
        if(end<=start)return 0.0;
        return optical.x*heightIntegral(camera.fogLayers[1].w+ray.y*start,
                                       ray.y,optical.y,end-start);
    }
    // Each participating fog layer uses the same source radiance.
    // Integrate each clipped optical depth on the current cloud segment.
    float tau=0.0;
    for(int i=0;i<count;++i){
        vec4 optical=camera.fogLayers[3*i],lo=camera.fogLayers[3*i+1],hi=camera.fogLayers[3*i+2];
        float start=max(a,optical.z),end=min(b,optical.w);
        if(end<=start||optical.x<=0.0)continue;
        if(hi.w>0.5){
            // Sequential slab calls: HLSL logical operators need not short circuit.
            if(abs(ray.x)<1.0e-12){if(lo.x>0.0||hi.x<0.0)continue;}
            else {float x=lo.x/ray.x,y=hi.x/ray.x;start=max(start,min(x,y));end=min(end,max(x,y));}
            if(abs(ray.y)<1.0e-12){if(lo.y>0.0||hi.y<0.0)continue;}
            else {float x=lo.y/ray.y,y=hi.y/ray.y;start=max(start,min(x,y));end=min(end,max(x,y));}
            if(abs(ray.z)<1.0e-12){if(lo.z>0.0||hi.z<0.0)continue;}
            else {float x=lo.z/ray.z,y=hi.z/ray.z;start=max(start,min(x,y));end=min(end,max(x,y));}
            if(end<=start)continue;
        }
        tau+=optical.x*heightIntegral(lo.w+ray.y*start,ray.y,optical.y,end-start);
    }
    return tau;
}

// Boundary radiance before view extinction. The background LUT already
// contains atmospheric transport, so never feed it into a joint sky march.
vec3 jointSkyTerminal(vec3 origin,vec3 ray,float boundary,bool ground){
    if(sceneLighting.parameters.x<=0.5)return vec3(0,0,0);
    vec3 sun=normalize(sceneLighting.directionToLight.xyz);
    if(ground){
        vec3 normal=normalize(origin+ray*boundary);
        return atmosphere.groundAlbedo.rgb*(max(0.0,dot(normal,sun))/PI)*
            sunTransmittance(normal*atmosphere.radiiScaleHeights.x,sun)*sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w;
    }
    float radius=0.5*sceneLighting.parameters.y,sr=sin(radius);
    if(radius>0.0&&dot(ray,sun)>=cos(radius))
        return sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w/max(PI*sr*sr,1e-12);
    return vec3(0,0,0);
}

void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    vec2 uv=gl_FragCoord.xy/vec2(textureSize(sceneHdr,0));
    vec4 hdr=texelFetch(sceneHdr,pixel,0);
    float z=texelFetch(sceneDepth,pixel,0).r;

    // Sky already contains atmosphere. Only opaque scene coverage is treated.
    bool skyPixel=hdr.a<camera.cameraUpSky.w;
    vec2 ndc=vec2(2*uv.x-1,1-2*uv.y);
    vec3 forward=camera.cameraForwardTan.xyz;
    vec3 ray=normalize(forward+camera.cameraRightAspect.xyz*(ndc.x*camera.cameraForwardTan.w*camera.cameraRightAspect.w)+
        camera.cameraUpSky.xyz*(ndc.y*camera.cameraForwardTan.w));
    float n=camera.fogDistance.y,f=camera.fogDistance.z;
    float distance=n*f/max(f-z*(f-n),0.00001)/max(dot(ray,forward),0.00001);
    if(skyPixel&&camera.fogDistance.x<0.5){
        float T=exp(-min(100.0,jointFogTau(ray,0.0,camera.fogSource.w)));
        outColor=vec4(T*hdr.rgb+(1.0-T)*camera.fogSource.rgb,1);return;
    }
    float surfaceDistance=distance;
    float bottom=atmosphere.radiiScaleHeights.x,top=atmosphere.radiiScaleHeights.y;
    float altitude0=atmosphere.reserved.x;
    vec3 origin=vec3(0,bottom+altitude0,0);
    float boundary=0;bool ground=false;
    if(!nearestBoundary(origin,ray,boundary,ground))boundary=0.0;
    distance=max(0.0,min(distance,boundary));
    if(skyPixel){
        float weatherEnd=ground?boundary:max(boundary,camera.fogSource.w);
        if(jointFogTau(ray,0.0,weatherEnd)<=0.0){outColor=vec4(hdr.rgb,1);return;}
        surfaceDistance=weatherEnd;
        distance=boundary;
        hdr.rgb=jointSkyTerminal(origin,ray,boundary,ground);
    }
    vec3 sun=normalize(sceneLighting.directionToLight.xyz);
    float phaseR=rayleighPhase(dot(ray,sun)),phaseM=miePhase(dot(ray,sun));
    vec3 through=vec3(1,1,1),scatter=vec3(0,0,0),fogScatter=vec3(0,0,0);
    float ds=distance/32.0;
     for(int i=0;i<(skyPixel?96:32)&&distance>0.0;++i){
        float left=float(i)*ds,right=(float(i)+1.0)*ds;
        if(skyPixel){
            float u=float(i)/96.0,v=float(i+1)/96.0;
            left=distance*u*u;right=distance*v*v;ds=right-left;
        }
        float t=skyPixel?0.5*(left+right):(float(i)+0.5)*ds;
        vec3 p=origin+ray*t;
        // Stable altitude difference, even on metre-scale local paths.
        float radial=length(p);
        float altitude=max(0.0,altitude0+t*(2.0*origin.y*ray.y+t)/max(1.0,radial+origin.y));
        vec3 r,m,extinction;
        mediumComponents(altitude,r,m,extinction);
        vec3 source=vec3(0,0,0);
        if(sceneLighting.parameters.x>0.5)source=sunTransmittance(p,sun)*(r*phaseR+m*phaseM)+
            multipleScattering(altitude,dot(p/max(1.0,radial),sun))*(r+m);
        float fogTau=jointFogTau(ray,left,right);
        // Optical depth adds per spectral channel. Keep the two source
        // accumulators separate so the authored Sun is applied exactly once.
        vec3 tau=extinction*ds;
        if(fogTau>0.0){
            tau+=fogTau;
            vec3 T=exp(-tau);
            vec3 weight;
            for(int c=0;c<3;++c)weight[c]=tau[c]<0.001?
                1.0-tau[c]*(0.5-tau[c]/6.0):(1.0-T[c])/tau[c];
            scatter+=through*source*ds*weight;
            fogScatter+=through*camera.fogSource.rgb*fogTau*weight;
            through*=T;
            continue;
        }
        // No fog in this segment: preserve the reference arithmetic.

        vec3 segmentT=exp(-tau);
        vec3 weight;
        for(int c=0;c<3;++c)weight[c]=tau[c]<0.001?ds*(1.0-0.5*tau[c]+tau[c]*tau[c]/6.0):
            (1.0-segmentT[c])/max(extinction[c],1e-30);
        scatter+=through*source*weight;
        through*=segmentT;
    }
    float tail=jointFogTau(ray,distance,surfaceDistance);
    if(tail>0.0){
        float T=exp(-min(100.0,tail));
        fogScatter+=through*camera.fogSource.rgb*(1.0-T);
        through*=T;
    }
    vec3 result=hdr.rgb*through+scatter*sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w+fogScatter;
    outColor=vec4(min(max(result,vec3(0)),vec3(65504)),1);
}
