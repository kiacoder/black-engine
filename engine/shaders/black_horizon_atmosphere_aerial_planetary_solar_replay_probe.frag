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
int probeRow=-1,probeSteps=0,probeCloudSteps=0;
bool probeCloud=false;
float probeWord=0.0;
bool probeFirstSource=false;
void mediumComponents(
    float altitude,
    out vec3 rayleigh,out vec3 mie,out vec3 extinction) {
    float rayleighExponent=-altitude/atmosphere.radiiScaleHeights.z;
    float r=exp(rayleighExponent);
    if(probeRow>=0&&probeSteps==0){    if(probeRow==131)probeWord=rayleighExponent;
    if(probeRow==132)probeWord=r;
}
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
    bool valid=transmittanceUv(position,sunDirection,uv);
    if(probeFirstSource){    if(probeRow==96)probeWord=(uv)[0];
    if(probeRow==97)probeWord=(uv)[1];
    if(probeRow==98)probeWord=valid?1.0:0.0;
}
    if (!valid)
        return vec3(0.0);
    vec3 sampled=clamp(textureLod(transmittanceLut,uv,0.0).rgb,0.0,1.0);
    if(probeFirstSource){    if(probeRow==99)probeWord=(sampled)[0];
    if(probeRow==100)probeWord=(sampled)[1];
    if(probeRow==101)probeWord=(sampled)[2];
}
    return sampled;
}
vec3 multipleScattering(float altitude,float sunZenithCos) {
    vec2 uv=vec2(
        clamp(0.5+0.5*sunZenithCos,0.0,1.0),
        clamp(
            altitude/
            (atmosphere.radiiScaleHeights.y-
             atmosphere.radiiScaleHeights.x),
            0.0,1.0));
    vec3 sampled=max(vec3(0.0),textureLod(multipleScatteringLut,uv,0.0).rgb);
    if(probeFirstSource){    if(probeRow==102)probeWord=(uv)[0];
    if(probeRow==103)probeWord=(uv)[1];
    if(probeRow==104)probeWord=(sampled)[0];
    if(probeRow==105)probeWord=(sampled)[1];
    if(probeRow==106)probeWord=(sampled)[2];
}
    return sampled;
}


layout(set=0,binding=3) uniform sampler2D sceneHdr;
layout(set=0,binding=7) uniform sampler2D sceneDepth;
layout(set=0,binding=5,std140) uniform Camera {
    vec4 fogDistance,fogSource,cameraForwardTan,cameraRightAspect,cameraUpSky;
    vec4 fogHeight,fogSun,fogSunDirection;
    vec4 fogLayers[96];
    vec4 cloudCenterActive,cloudInvRadiiPeak,cloudMinExtinction,cloudMax;
    vec4 cloudSource,cloudSun,cloudSunDirectionAlbedo,cloudDetail;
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

float cloudGradientNoise(vec3 q,float scale) {
    vec3 p=q*scale+17.0;
    ivec3 cell=ivec3(floor(p));
    vec3 f=p-vec3(cell);
    vec3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum=0.0;
    for(int z=0;z<2;++z)
    for(int y=0;y<2;++y)
    for(int x=0;x<2;++x) {
        uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        vec3 d=f-vec3(x,y,z);
        uint g=h&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float v=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=v*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
float cloudLightTransport(float phase,float solar) {
    float w=camera.cloudDetail.w;
    if(w<=0.0)return phase*solar;
    return (1.0-w)*phase*solar+w*pow(solar,0.35);
}
void jointSegment(float tf,float tc,vec3 cloudLight,inout float T,inout vec3 scatter) {
    float tau=tf+tc;
    if(tau<=0.0)return;
    float stepT=exp(-min(tau,100.0));
    float weight=T*(tau<0.001?tau*(1.0-0.5*tau):1.0-stepT);
    scatter+=weight*((tf*camera.fogSource.rgb+tc*cloudLight)/tau);
    T*=stepT;
}
bool planetaryRootsAt(vec3 pos,float alt,vec3 ray,float h,out float lo,out float hi) {
    float R=camera.cloudInvRadiiPeak.x;
    float b=dot(pos,ray);
    float c=(alt-h)*(2.0*R+alt+h);
    float disc=b*b-c;
    lo=0.0;hi=0.0;
    if(disc<=0.0)return false;
    float root=sqrt(disc);
    float q=-b-(b>=0.0?root:-root);
    if(q==0.0)return false;
    float other=c/q;
    lo=min(q,other);hi=max(q,other);
    return true;
}
bool planetaryRoots(vec3 ray,float h,out float lo,out float hi) {
    return planetaryRootsAt(camera.cloudCenterActive.xyz,camera.cloudMax.x,ray,h,lo,hi);
}
float planetaryAltitudeAt(vec3 pos,float alt,vec3 ray,float t) {
    float R=camera.cloudInvRadiiPeak.x;
    return alt+t*(2.0*dot(pos,ray)+t)/max(1.0,length(pos+ray*t)+R+alt);
}
float planetaryDensityRadial(vec3 pos,float sampleAlt,float radial) {
    float R=camera.cloudInvRadiiPeak.x;
    float h=(sampleAlt-camera.cloudInvRadiiPeak.y)/(camera.cloudInvRadiiPeak.z-camera.cloudInvRadiiPeak.y);
    float coverage=camera.cloudMax.w;
    if(h<=0.0||h>=1.0||coverage<=0.0)return 0.0;
    vec3 offset=camera.cloudMinExtinction.xyz;
    float scale=camera.cloudDetail.x;
    vec3 weatherPos=(pos*(R/radial)-offset)/scale;
    vec3 detailPos=(pos-offset)/scale;
    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return camera.cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*cloudGradientNoise(detailPos,8.0));
}
float planetaryDensityAt(vec3 pos,float sampleAlt) {return planetaryDensityRadial(pos,sampleAlt,length(pos));}
float planetarySolarTau(vec3 pos,float alt,vec3 sun,float a,float b) {
    if(b<=a)return 0.0;
    const int samples=12;
    float ds=(b-a)/float(samples),sum=0.0;
    for(int j=0;j<samples;++j){
        float t=a+(float(j)+0.5)*ds;
        sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));
    }
    return sum*ds*camera.cloudMinExtinction.w;
}
#define F uintBitsToFloat
layout(std430,set=0,binding=14) readonly buffer SolarOptical {uint solarOptical[];};
layout(std430,set=0,binding=15) readonly buffer SolarTable {uint solarTable[];};
bool solarColumn(uint col,float lz,out float tau){
    uint i=4u+4u*col,first=solarTable[i],segments=solarTable[i+1u];
    tau=0.0;
    if(segments==0u||segments>256u||first>=solarTable[2]||segments>=solarTable[2]-first)return false;
    float q=clamp((lz-F(solarTable[i+2u]))*F(solarTable[i+3u]),0.0,1.0)*float(segments);
    uint z=min(uint(q),segments-1u);
    tau=mix(F(solarOptical[first+z]),F(solarOptical[first+z+1u]),q-float(z));
    return true;
}
bool solarCache(vec3 pos,float alt,vec3 sun,out float result){
    result=0.0;
    if(alt<=camera.cloudInvRadiiPeak.y||alt>=camera.cloudInvRadiiPeak.z||dot(pos,sun)<0.15*length(pos))return false;
    uint w=solarTable[0],h=solarTable[1],i=4u+4u*w*h;
    vec3 center=vec3(F(solarTable[i]),F(solarTable[i+1u]),F(solarTable[i+2u]));
    vec3 right=vec3(F(solarTable[i+4u]),F(solarTable[i+5u]),F(solarTable[i+6u]));
    vec3 up=vec3(F(solarTable[i+8u]),F(solarTable[i+9u]),F(solarTable[i+10u]));
    vec3 delta=pos-center;
    float hw=F(solarTable[i+3u]),hh=F(solarTable[i+7u]),forward=F(solarTable[i+11u]),lz=dot(delta,sun);
    float lx=dot(delta,right),ly=dot(delta,up);
    if(abs(lx)>hw||abs(ly)>hh||lz<-8000.0||lz>forward)return false;
    if(planetaryAltitudeAt(pos,alt,sun,forward-lz)<=camera.cloudInvRadiiPeak.z+1.0)return false;
    float fx=clamp((lx+hw)/(2.0*hw),0.0,1.0)*float(w-1u);
    float fy=clamp((ly+hh)/(2.0*hh),0.0,1.0)*float(h-1u);
    uint x=min(uint(fx),w-2u),y=min(uint(fy),h-2u);
    float ux=fx-float(x),uy=fy-float(y),tau=0.0;
    for(uint dy=0u;dy<2u;++dy)for(uint dx=0u;dx<2u;++dx){
        float v;
        if(!solarColumn((y+dy)*w+x+dx,lz,v))return false;
        tau+=v*(dx!=0u?ux:1.0-ux)*(dy!=0u?uy:1.0-uy);
    }
    result=exp(-min(tau,100.0));return true;
}
float planetarySolarT(vec3 pos,float alt) {
    vec3 sun=camera.cloudSunDirectionAlbedo.xyz;
    float cached; if(solarCache(pos,alt,sun,cached))return cached;
    float lo,hi;
    if(planetaryRootsAt(pos,alt,sun,0.0,lo,hi)&&lo>=0.0&&hi>0.0)return 0.0;
    if(!planetaryRootsAt(pos,alt,sun,camera.cloudInvRadiiPeak.z,lo,hi))return 1.0;
    float a=max(0.0,lo),b=hi,innerLo,innerHi,tau=0.0;
    if(planetaryRootsAt(pos,alt,sun,camera.cloudInvRadiiPeak.y,innerLo,innerHi)){
        tau+=planetarySolarTau(pos,alt,sun,a,min(b,innerLo));
        tau+=planetarySolarTau(pos,alt,sun,max(a,innerHi),b);
    }else tau=planetarySolarTau(pos,alt,sun,a,b);
    return exp(-min(tau,100.0));
}
bool planetaryInterval(vec3 ray,float a,float b,float residualLimit,inout float T,inout vec3 scatter) {
    if(b<=a)return false;
    const int samples=64;
    float ds=(b-a)/float(samples);
    float g=camera.cloudSun.w,mu=clamp(dot(ray,camera.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    for(int i=0;i<samples;++i){
        float left=a+float(i)*ds,right=a+float(i+1)*ds;
        float t=(left+right)*0.5;
        vec3 pos=camera.cloudCenterActive.xyz+ray*t;
        float alt=planetaryAltitudeAt(camera.cloudCenterActive.xyz,camera.cloudMax.x,ray,t);
        float tc=planetaryDensityAt(pos,alt)*camera.cloudMinExtinction.w*ds;
        vec3 source=camera.cloudSource.rgb;
        if(tc>0.0&&camera.cloudSource.w>0.5){
            float cachedSolar=planetarySolarT(pos,alt);
            source=camera.cloudSunDirectionAlbedo.w*(source+camera.cloudSun.rgb*cloudLightTransport(phase,cachedSolar));
        }
        jointSegment(jointFogTau(ray,left,right),tc,source,T,scatter);
    }
    return false;
}
vec4 planetaryWeather(vec3 ray,float path,vec3 hdr) {
    float T=1.0;
    vec3 scatter=vec3(0.0);
    float groundLo,groundHi;
    float limit=path;
    // Conservative bound for all remaining cloud, fog and background radiance.
    float g=camera.cloudSun.w,mu=clamp(dot(ray,camera.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    vec3 upper=camera.cloudSource.rgb;
    if(camera.cloudSource.w>0.5)upper=camera.cloudSunDirectionAlbedo.w*(upper+camera.cloudSun.rgb*max(phase,1.0));
    upper=max(max(upper,abs(hdr)),camera.fogSource.rgb);
    float residualLimit=0.00025/max(1.0,max(upper.x,max(upper.y,upper.z)));
    if(camera.cloudMax.x<0.0)limit=0.0;
    else if(planetaryRoots(ray,0.0,groundLo,groundHi)&&groundHi>0.0)
        limit=min(limit,max(0.0,groundLo));
    float a,b;
    float cursor=0.0;
    if(planetaryRoots(ray,camera.cloudInvRadiiPeak.z,a,b)){
        a=max(a,0.0);b=min(b,limit);
        if(b>a){
            float innerLo,innerHi;
            bool inner=planetaryRoots(ray,camera.cloudInvRadiiPeak.y,innerLo,innerHi);
            float firstEnd=inner?min(b,innerLo):b;
            if(firstEnd>a){
                jointSegment(jointFogTau(ray,cursor,a),0.0,vec3(0.0),T,scatter);
                if(planetaryInterval(ray,a,firstEnd,residualLimit,T,scatter))return vec4(scatter,0.0);
                cursor=firstEnd;
            }
            float secondStart=max(a,innerHi);
            if(inner&&b>secondStart){
                jointSegment(jointFogTau(ray,cursor,secondStart),0.0,vec3(0.0),T,scatter);
                if(planetaryInterval(ray,secondStart,b,residualLimit,T,scatter))return vec4(scatter,0.0);
                cursor=b;
            }
        }
    }
    jointSegment(jointFogTau(ray,cursor,path),0.0,vec3(0.0),T,scatter);
    return vec4(scatter,T);
}

// Atmospheric source is unit-Sun; fog and cloud sources already carry
// authored radiance. They share RGB transmission but not source scaling.
void combinedStep(vec3 ray,float left,float right,float ds,float atmosphereEnd,
    float tc,vec3 cloudLight,inout vec3 T,inout vec3 scatter,inout vec3 weatherScatter){
    if(ds<=0.0)return;
    float tf=jointFogTau(ray,left,right);
    vec3 extinction=vec3(0,0,0),source=vec3(0,0,0);
    float atmDs=max(0.0,min(right,atmosphereEnd)-left);
    float middle=left+0.5*atmDs;
    if(atmDs>0.0){
        float altitude0=atmosphere.reserved.x,bottom=atmosphere.radiiScaleHeights.x;
        vec3 origin=vec3(0,bottom+altitude0,0);
        vec3 pos=origin+ray*middle;
        float radial=length(pos);
        float altitude=max(0.0,altitude0+middle*(2.0*origin.y*ray.y+middle)/max(1.0,radial+origin.y));
        vec3 r,m;
        mediumComponents(altitude,r,m,extinction);
        if(probeRow>=0&&probeSteps==0){    if(probeRow==79)probeWord=(pos)[0];
    if(probeRow==80)probeWord=(pos)[1];
    if(probeRow==81)probeWord=(pos)[2];
    if(probeRow==82)probeWord=radial;
    if(probeRow==83)probeWord=altitude;
    if(probeRow==88)probeWord=(r)[0];
    if(probeRow==89)probeWord=(r)[1];
    if(probeRow==90)probeWord=(r)[2];
    if(probeRow==91)probeWord=(m)[0];
    if(probeRow==92)probeWord=(m)[1];
    if(probeRow==93)probeWord=(m)[2];
}
        if(sceneLighting.parameters.x>0.5){
            vec3 sun=normalize(sceneLighting.directionToLight.xyz);
            float mu=dot(ray,sun);
            float pr=rayleighPhase(mu),pm=miePhase(mu);
            probeFirstSource=probeRow>=0&&probeSteps==0;
            vec3 direct=sunTransmittance(pos,sun)*(r*pr+m*pm);
            vec3 multiSource=multipleScattering(altitude,dot(pos/max(1.0,radial),sun))*(r+m);
            source=direct+multiSource;
            if(probeFirstSource){    if(probeRow==84)probeWord=(sun)[0];
    if(probeRow==85)probeWord=(sun)[1];
    if(probeRow==86)probeWord=(sun)[2];
    if(probeRow==87)probeWord=mu;
    if(probeRow==94)probeWord=pr;
    if(probeRow==95)probeWord=pm;
    if(probeRow==107)probeWord=(direct)[0];
    if(probeRow==108)probeWord=(direct)[1];
    if(probeRow==109)probeWord=(direct)[2];
    if(probeRow==110)probeWord=(multiSource)[0];
    if(probeRow==111)probeWord=(multiSource)[1];
    if(probeRow==112)probeWord=(multiSource)[2];
    if(probeRow==129)probeWord=dot(sceneLighting.directionToLight.xyz,sceneLighting.directionToLight.xyz);
    if(probeRow==130)probeWord=inversesqrt(dot(sceneLighting.directionToLight.xyz,sceneLighting.directionToLight.xyz));
}
            probeFirstSource=false;
        }
    }
    vec3 tau=extinction*atmDs+tf+tc;
    vec3 stepT=exp(-tau),weight;
    for(int c=0;c<3;++c)weight[c]=tau[c]<0.001?
        1.0-tau[c]*(0.5-tau[c]/6.0):(1.0-stepT[c])/tau[c];
    scatter+=T*source*atmDs*weight;
    weatherScatter+=T*(tf*camera.fogSource.rgb+tc*cloudLight)*weight;
    T*=stepT;
    if(probeRow>=0){
        if(probeSteps==0){
    if(probeRow==21)probeWord=(vec4(left,right,atmDs,tf))[0];
    if(probeRow==22)probeWord=(vec4(left,right,atmDs,tf))[1];
    if(probeRow==23)probeWord=(vec4(left,right,atmDs,tf))[2];
    if(probeRow==24)probeWord=(vec4(left,right,atmDs,tf))[3];
    if(probeRow==25)probeWord=(extinction)[0];
    if(probeRow==26)probeWord=(extinction)[1];
    if(probeRow==27)probeWord=(extinction)[2];
    if(probeRow==28)probeWord=(source)[0];
    if(probeRow==29)probeWord=(source)[1];
    if(probeRow==30)probeWord=(source)[2];
    if(probeRow==31)probeWord=(tau)[0];
    if(probeRow==32)probeWord=(tau)[1];
    if(probeRow==33)probeWord=(tau)[2];
    if(probeRow==34)probeWord=(stepT)[0];
    if(probeRow==35)probeWord=(stepT)[1];
    if(probeRow==36)probeWord=(stepT)[2];
    if(probeRow==37)probeWord=(scatter)[0];
    if(probeRow==38)probeWord=(scatter)[1];
    if(probeRow==39)probeWord=(scatter)[2];
    if(probeRow==40)probeWord=(weatherScatter)[0];
    if(probeRow==41)probeWord=(weatherScatter)[1];
    if(probeRow==42)probeWord=(weatherScatter)[2];

        }
        if(probeCloud&&probeCloudSteps==0){
    if(probeRow==43)probeWord=(vec4(left,right,tc,tf))[0];
    if(probeRow==44)probeWord=(vec4(left,right,tc,tf))[1];
    if(probeRow==45)probeWord=(vec4(left,right,tc,tf))[2];
    if(probeRow==46)probeWord=(vec4(left,right,tc,tf))[3];
    if(probeRow==47)probeWord=(extinction)[0];
    if(probeRow==48)probeWord=(extinction)[1];
    if(probeRow==49)probeWord=(extinction)[2];
    if(probeRow==50)probeWord=(source)[0];
    if(probeRow==51)probeWord=(source)[1];
    if(probeRow==52)probeWord=(source)[2];
    if(probeRow==53)probeWord=(tau)[0];
    if(probeRow==54)probeWord=(tau)[1];
    if(probeRow==55)probeWord=(tau)[2];
    if(probeRow==56)probeWord=(stepT)[0];
    if(probeRow==57)probeWord=(stepT)[1];
    if(probeRow==58)probeWord=(stepT)[2];
    if(probeRow==59)probeWord=(scatter)[0];
    if(probeRow==60)probeWord=(scatter)[1];
    if(probeRow==61)probeWord=(scatter)[2];
    if(probeRow==62)probeWord=(weatherScatter)[0];
    if(probeRow==63)probeWord=(weatherScatter)[1];
    if(probeRow==64)probeWord=(weatherScatter)[2];

        }
        ++probeSteps;
        if(probeCloud)++probeCloudSteps;
    }
}
void combinedClear(vec3 ray,float a,float b,float atmosphereEnd,bool sky,
    inout vec3 T,inout vec3 scatter,inout vec3 weatherScatter){
    if(b<=a)return;
    float stop=min(b,atmosphereEnd);
    if(stop>a){
        int steps=sky?96:32;
        float ds=(stop-a)/float(steps);
         for(int i=0;i<steps;++i){
            float l=a+float(i)*ds,r=a+float(i+1)*ds;
            if(sky){
                float u=float(i)/float(steps),v=float(i+1)/float(steps);
                l=a+(stop-a)*u*u;r=a+(stop-a)*v*v;
            }
            combinedStep(ray,l,r,sky?r-l:ds,atmosphereEnd,0.0,vec3(0,0,0),T,scatter,weatherScatter);
        }
    }
    float tf=jointFogTau(ray,max(a,stop),b);
    if(tf>0.0){
        float tr=exp(-min(100.0,tf));
        weatherScatter+=T*camera.fogSource.rgb*(1.0-tr);T*=tr;
    }
}
void combinedCloud(vec3 ray,float a,float b,float atmosphereEnd,
    inout vec3 T,inout vec3 scatter,inout vec3 weatherScatter){
    if(b<=a)return;
    const int samples=64;
    float ds=(b-a)/float(samples);
    float twiceDot=2.0*dot(camera.cloudCenterActive.xyz,ray),planetRadius=camera.cloudInvRadiiPeak.x;
    float g=camera.cloudSun.w,mu=clamp(dot(ray,camera.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
     for(int i=0;i<samples;++i){
        float left=a+float(i)*ds,right=a+float(i+1)*ds,t=(left+right)*0.5;
        vec3 pos=camera.cloudCenterActive.xyz+ray*t;
        float radial=length(pos);
        float alt=camera.cloudMax.x+t*(twiceDot+t)/max(1.0,radial+planetRadius+camera.cloudMax.x);
        float tc=planetaryDensityRadial(pos,alt,radial)*camera.cloudMinExtinction.w*ds;
        vec3 source=camera.cloudSource.rgb;
        if(tc>0.0&&camera.cloudSource.w>0.5)
            source=camera.cloudSunDirectionAlbedo.w*(source+camera.cloudSun.rgb*cloudLightTransport(phase,planetarySolarT(pos,alt)));
        probeCloud=true;
        combinedStep(ray,left,right,ds,atmosphereEnd,tc,source,T,scatter,weatherScatter);
        probeCloud=false;
    }
}
bool combinedShell(vec3 ray,float path,float atmosphereEnd,bool sky,vec3 hdr,out vec3 result){
    result=hdr;
    if(camera.cloudMax.w<=0.0||camera.cloudInvRadiiPeak.w<=0.0||camera.cloudMinExtinction.w<=0.0)return false;
    float limit=min(path,camera.fogSource.w),groundLo,groundHi;
    if(camera.cloudMax.x<0.0)return false;
    if(planetaryRoots(ray,0.0,groundLo,groundHi)&&groundHi>0.0)
        limit=min(limit,max(0.0,groundLo));
    float a,b;
    if(!planetaryRoots(ray,camera.cloudInvRadiiPeak.z,a,b))return false;
    a=max(0.0,a);b=min(b,limit);
    if(b<=a)return false;
    float il,ih;bool inner=planetaryRoots(ray,camera.cloudInvRadiiPeak.y,il,ih);
    float firstEnd=inner?min(b,il):b,secondStart=max(a,ih);
    if(probeRow==17)probeWord=(vec4(a,b,firstEnd,secondStart))[0];
    if(probeRow==18)probeWord=(vec4(a,b,firstEnd,secondStart))[1];
    if(probeRow==19)probeWord=(vec4(a,b,firstEnd,secondStart))[2];
    if(probeRow==20)probeWord=(vec4(a,b,firstEnd,secondStart))[3];

    if(firstEnd<=a&&(!inner||b<=secondStart))return false;
    vec3 T=vec3(1,1,1),scatter=vec3(0,0,0),weatherScatter=vec3(0,0,0);
    float cursor=0.0;
    if(firstEnd>a){
        combinedClear(ray,cursor,a,atmosphereEnd,sky,T,scatter,weatherScatter);
        combinedCloud(ray,a,firstEnd,atmosphereEnd,T,scatter,weatherScatter);
        cursor=firstEnd;
    }
    if(inner&&b>secondStart){
        combinedClear(ray,cursor,secondStart,atmosphereEnd,sky,T,scatter,weatherScatter);
        combinedCloud(ray,secondStart,b,atmosphereEnd,T,scatter,weatherScatter);
        cursor=b;
    }
    combinedClear(ray,cursor,path,atmosphereEnd,sky,T,scatter,weatherScatter);
    result=hdr*T+scatter*sceneLighting.colorAndLux.rgb*sceneLighting.colorAndLux.w+weatherScatter;
    if(probeRow==65)probeWord=(T)[0];
    if(probeRow==66)probeWord=(T)[1];
    if(probeRow==67)probeWord=(T)[2];
    if(probeRow==68)probeWord=(scatter)[0];
    if(probeRow==69)probeWord=(scatter)[1];
    if(probeRow==70)probeWord=(scatter)[2];
    if(probeRow==71)probeWord=(weatherScatter)[0];
    if(probeRow==72)probeWord=(weatherScatter)[1];
    if(probeRow==73)probeWord=(weatherScatter)[2];

    return true;
}

vec4 probeBytes(uint word){
    return vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
float probeUniform(int word){
    int v=word/4,c=word%4;
    if(v==0)return camera.fogDistance[c];
    if(v==1)return camera.fogSource[c];
    if(v==2)return camera.cameraForwardTan[c];
    if(v==3)return camera.cameraRightAspect[c];
    if(v==4)return camera.cameraUpSky[c];
    if(v==5)return camera.fogHeight[c];
    if(v==6)return camera.fogSun[c];
    if(v==7)return camera.fogSunDirection[c];
    if(v<104)return camera.fogLayers[v-8][c];
    if(v==104)return camera.cloudCenterActive[c];
    if(v==105)return camera.cloudInvRadiiPeak[c];
    if(v==106)return camera.cloudMinExtinction[c];
    if(v==107)return camera.cloudMax[c];
    if(v==108)return camera.cloudSource[c];
    if(v==109)return camera.cloudSun[c];
    if(v==110)return camera.cloudSunDirectionAlbedo[c];
    if(v==111)return camera.cloudDetail[c];
    if(v==112)return atmosphere.radiiScaleHeights[c];
    if(v==113)return atmosphere.rayleighScattering[c];
    if(v==114)return atmosphere.mieScatteringPhase[c];
    if(v==115)return atmosphere.mieExtinction[c];
    if(v==116)return atmosphere.ozoneAbsorption[c];
    if(v==117)return atmosphere.ozoneLayer[c];
    if(v==118)return atmosphere.groundAlbedo[c];
    if(v==119)return atmosphere.reserved[c];
    if(v==120)return sceneLighting.directionToLight[c];
    if(v==121)return sceneLighting.colorAndLux[c];
    if(v==122)return sceneLighting.ambientRadiance[c];
    if(v==123)return sceneLighting.parameters[c];
    return 0.0;
}

vec4 probeOutput(vec4 color){
    if(probeRow==74)probeWord=(color.rgb)[0];
    if(probeRow==75)probeWord=(color.rgb)[1];
    if(probeRow==76)probeWord=(color.rgb)[2];
    if(probeRow==77)probeWord=float(probeSteps);
    if(probeRow==78)probeWord=float(probeCloudSteps);

    if(probeRow>=0)return probeBytes(floatBitsToUint(probeWord));
    return color;
}
void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    if(pixel.y==0&&pixel.x<496){
        outColor=probeBytes(floatBitsToUint(probeUniform(pixel.x)));return;
    }
    if(pixel.y>=1&&pixel.y<=139){
        probeRow=pixel.y-1;
        probeWord=0.0;
        pixel.y=textureSize(sceneHdr,0).y/2;
    }

    vec2 uv=(probeRow>=0?vec2(pixel)+vec2(0.5):gl_FragCoord.xy)/vec2(textureSize(sceneHdr,0));
    vec4 hdr=texelFetch(sceneHdr,pixel,0);
    float z=texelFetch(sceneDepth,pixel,0).r;
    if(probeRow==0)probeWord=z;
    if(probeRow==1)probeWord=(hdr)[0];
    if(probeRow==2)probeWord=(hdr)[1];
    if(probeRow==3)probeWord=(hdr)[2];
    if(probeRow==4)probeWord=(hdr)[3];
    if(probeRow==5)probeWord=(uv)[0];
    if(probeRow==6)probeWord=(uv)[1];


    // Sky already contains atmosphere. Only opaque scene coverage is treated.
    bool skyPixel=hdr.a<camera.cameraUpSky.w;
    vec2 ndc=vec2(2*uv.x-1,1-2*uv.y);
    if(probeRow==7)probeWord=(ndc)[0];
    if(probeRow==8)probeWord=(ndc)[1];

    vec3 forward=camera.cameraForwardTan.xyz;
    float rightFirstMultiply=ndc.x*camera.cameraForwardTan.w;
    float rightScale=rightFirstMultiply*camera.cameraRightAspect.w;
    float upScale=ndc.y*camera.cameraForwardTan.w;
    vec3 rightTerm=camera.cameraRightAspect.xyz*rightScale;
    vec3 upTerm=camera.cameraUpSky.xyz*upScale;
    vec3 rayPartial=forward+rightTerm;
    vec3 rayRaw=rayPartial+upTerm;
    vec3 ray=normalize(rayRaw);
    if(probeRow==9)probeWord=(ray)[0];
    if(probeRow==10)probeWord=(ray)[1];
    if(probeRow==11)probeWord=(ray)[2];

    if(probeRow==113)probeWord=rightScale;
    if(probeRow==114)probeWord=upScale;
    if(probeRow==115)probeWord=(rightTerm)[0];
    if(probeRow==116)probeWord=(rightTerm)[1];
    if(probeRow==117)probeWord=(rightTerm)[2];
    if(probeRow==118)probeWord=(upTerm)[0];
    if(probeRow==119)probeWord=(upTerm)[1];
    if(probeRow==120)probeWord=(upTerm)[2];
    if(probeRow==121)probeWord=(rayPartial)[0];
    if(probeRow==122)probeWord=(rayPartial)[1];
    if(probeRow==123)probeWord=(rayPartial)[2];
    if(probeRow==124)probeWord=(rayRaw)[0];
    if(probeRow==125)probeWord=(rayRaw)[1];
    if(probeRow==126)probeWord=(rayRaw)[2];
    if(probeRow==127)probeWord=dot(rayRaw,rayRaw);
    if(probeRow==128)probeWord=inversesqrt(dot(rayRaw,rayRaw));
    if(probeRow==133)probeWord=ndc.x;
    if(probeRow==134)probeWord=camera.cameraForwardTan.w;
    if(probeRow==135)probeWord=camera.cameraRightAspect.w;
    if(probeRow==136)probeWord=rightFirstMultiply;
    if(probeRow==137)probeWord=ndc.x*(camera.cameraForwardTan.w*camera.cameraRightAspect.w);
    if(probeRow==138)probeWord=float(floatBitsToUint(rightTerm.y)>>31);

    float n=camera.fogDistance.y,f=camera.fogDistance.z;
    float distance=n*f/max(f-z*(f-n),0.00001)/max(dot(ray,forward),0.00001);
    if(skyPixel&&camera.fogDistance.x<0.5){
        vec4 transport=planetaryWeather(ray,camera.fogSource.w,hdr.rgb);
        outColor=probeOutput(vec4(transport.rgb+transport.a*hdr.rgb,1));return;
    }
    float surfaceDistance=distance;
    if(probeRow==12)probeWord=distance;

    float bottom=atmosphere.radiiScaleHeights.x,top=atmosphere.radiiScaleHeights.y;
    float altitude0=atmosphere.reserved.x;
    vec3 origin=vec3(0,bottom+altitude0,0);
    float boundary=0;bool ground=false;
    if(!nearestBoundary(origin,ray,boundary,ground))boundary=0.0;
    if(probeRow==13)probeWord=boundary;

    distance=max(0.0,min(distance,boundary));
    vec3 originalSky=hdr.rgb;
    if(!skyPixel&&all(equal(atmosphere.rayleighScattering.rgb+atmosphere.mieExtinction.rgb+atmosphere.ozoneAbsorption.rgb,vec3(0)))){
        vec4 transport=planetaryWeather(ray,min(surfaceDistance,camera.fogSource.w),hdr.rgb);
        outColor=probeOutput(vec4(transport.rgb+transport.a*hdr.rgb,1));return;
    }
    if(skyPixel){
        surfaceDistance=ground?boundary:max(boundary,camera.fogSource.w);
        distance=boundary;
        hdr.rgb=jointSkyTerminal(origin,ray,boundary,ground);
    }
    vec3 sun=normalize(sceneLighting.directionToLight.xyz);
    float phaseR=rayleighPhase(dot(ray,sun)),phaseM=miePhase(dot(ray,sun));
    vec3 jointResult;
    if(probeRow==14)probeWord=(hdr.rgb)[0];
    if(probeRow==15)probeWord=(hdr.rgb)[1];
    if(probeRow==16)probeWord=(hdr.rgb)[2];

    if(combinedShell(ray,surfaceDistance,distance,skyPixel,hdr.rgb,jointResult)){outColor=probeOutput(vec4(min(max(jointResult,vec3(0)),vec3(65504)),1));return;}
    if(skyPixel&&jointFogTau(ray,0.0,surfaceDistance)<=0.0){
        hdr.rgb=originalSky;
        outColor=probeOutput(vec4(hdr.rgb,1));return;
    }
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
    outColor=probeOutput(vec4(min(max(result,vec3(0)),vec3(65504)),1));
}
