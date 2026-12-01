#pragma once
namespace black::horizon::shaders {
inline constexpr char kPlanetaryHistoryHlsl[]=R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D<float4> sceneHdr : register(t3);
Texture2D<float> sceneDepth : register(t7);
Texture2D<float4> cloudDensityAtlas : register(t8);
SamplerState cloudDensitySampler : register(s8);
cbuffer WeatherParams : register(b5) {
    float4 fogDistance;       // density/m, near, far, start
    float4 fogSource;         // RGB source, sky integration horizon in meters
    float4 cameraForwardTan;  // unit forward XYZ, tan(vertical half FOV)
    float4 cameraRightAspect; // unit right XYZ, aspect width/height
    float4 cameraUpSky;       // unit up XYZ, opaque coverage threshold
    float4 fogHeight;         // falloff/m, camera Y relative to fog datum, reserved
    float4 fogSun;            // direct irradiance / (4 pi), HG anisotropy
    float4 fogSunDirection;   // normalized direction toward light
    float4 fogLayers[96];     // 32 layers: optical, relative min/datum, relative max/bounded
    float4 cloudCenterActive;
    float4 cloudInvRadiiPeak;
    float4 cloudMinExtinction;
    float4 cloudMax;
    float4 cloudSource; // RGB ambient or constant source; w selects sunlight
    float4 cloudSun; // RGB irradiance / 4pi, HG g
    float4 cloudSunDirectionAlbedo;
    float4 cloudDetail; // x: procedural lobe blend
};
// Integrate the actual segment, not a difference of large cumulative
// integrals. Split at the density datum; below it density stays capped.
// Use the lower altitude endpoint and a stable exponential mean to
// avoid overflow on descending rays and cancellation near horizontal.
#define F asfloat
StructuredBuffer<uint> solarOptical : register(t10);
StructuredBuffer<uint> solarTable : register(t11);
StructuredBuffer<uint> history : register(t12);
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
float cloudGradientNoise(float3 q,float scale) {
    float3 p=q*scale+17.0;
    int3 cell=int3(floor(p));
    float3 f=p-float3(cell);
    float3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum=0.0;
    // Keep the lattice evaluation loop compact for the legacy D3D
    // runtime compiler; avoid forced expansion inside nested ray marches.
    [loop] for(int corner=0;corner<8;++corner) {
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        float3 d=f-float3(x,y,z);
        uint g=h&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float v=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=v*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
float cloudLightTransport(float phase,float solar) {
    float w=cloudDetail.w;
    if(w<=0.0)return phase*solar;
    return (1.0-w)*phase*solar+w*pow(solar,0.35);
}
float jointFogTau(float3 ray,float a,float b) {
    int count=min(32,int(fogHeight.w));
    if(count<=0)return 0.0;
    if(count==1&&fogLayers[2].w<=0.5){
        float4 optical=fogLayers[0];
        float start=max(a,optical.z),end=min(b,optical.w);
        if(end<=start)return 0.0;
        return optical.x*heightIntegral(fogLayers[1].w+ray.y*start,
                                       ray.y,optical.y,end-start);
    }
    // Each participating fog layer uses the same source radiance.
    // Integrate each clipped optical depth on the current cloud segment.
    float tau=0.0;
    [loop] for(int i=0;i<count;++i){
        float4 optical=fogLayers[3*i],lo=fogLayers[3*i+1],hi=fogLayers[3*i+2];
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
void jointSegment(float tf,float tc,float3 cloudLight,inout float T,inout float3 scatter) {
    float tau=tf+tc;
    if(tau<=0.0)return;
    float stepT=exp(-min(tau,100.0));
    float weight=T*(tau<0.001?tau*(1.0-0.5*tau):1.0-stepT);
    scatter+=weight*((tf*fogSource.rgb+tc*cloudLight)/tau);
    T*=stepT;
}
bool planetaryRootsAt(float3 pos,float alt,float3 ray,float h,out float lo,out float hi) {
    float R=cloudInvRadiiPeak.x;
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
bool planetaryRoots(float3 ray,float h,out float lo,out float hi) {
    return planetaryRootsAt(cloudCenterActive.xyz,cloudMax.x,ray,h,lo,hi);
}
float planetaryAltitudeAt(float3 pos,float alt,float3 ray,float t) {
    float R=cloudInvRadiiPeak.x;
    return alt+t*(2.0*dot(pos,ray)+t)/max(1.0,length(pos+ray*t)+R+alt);
}
float planetaryDensityAt(float3 pos,float sampleAlt) {
    float R=cloudInvRadiiPeak.x;
    float radial=length(pos);
    float h=(sampleAlt-cloudInvRadiiPeak.y)/(cloudInvRadiiPeak.z-cloudInvRadiiPeak.y);
    float coverage=cloudMax.w;
    if(h<=0.0||h>=1.0||coverage<=0.0)return 0.0;
    float3 offset=cloudMinExtinction.xyz;
    float scale=cloudDetail.x;
    float3 weatherPos=(pos*(R/radial)-offset)/scale;
    float3 detailPos=(pos-offset)/scale;
    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*cloudGradientNoise(detailPos,8.0));
}
float planetarySolarTau(float3 pos,float alt,float3 sun,float a,float b) {
    if(b<=a)return 0.0;
    const int samples=12;
    float ds=(b-a)/float(samples),sum=0.0;
    [loop] for(int j=0;j<samples;++j){
        float t=a+(float(j)+0.5)*ds;
        sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));
    }
    return sum*ds*cloudMinExtinction.w;
}
bool solarColumn(uint col,float lz,out float tau){
    uint i=4u+4u*col,first=solarTable[i],segments=solarTable[i+1u];
    tau=0.0;
    if(segments==0u||segments>256u||first>=solarTable[2]||segments>=solarTable[2]-first)return false;
    float q=clamp((lz-F(solarTable[i+2u]))*F(solarTable[i+3u]),0.0,1.0)*float(segments);
    uint z=min(uint(q),segments-1u);
    tau=lerp(F(solarOptical[first+z]),F(solarOptical[first+z+1u]),q-float(z));
    return true;
}
bool solarCache(float3 pos,float alt,float3 sun,out float result){
    result=0.0;
    if(alt<=cloudInvRadiiPeak.y||alt>=cloudInvRadiiPeak.z||dot(pos,sun)<0.15*length(pos))return false;
    uint w=solarTable[0],h=solarTable[1],i=4u+4u*w*h;
    float3 center=float3(F(solarTable[i]),F(solarTable[i+1u]),F(solarTable[i+2u]));
    float3 right=float3(F(solarTable[i+4u]),F(solarTable[i+5u]),F(solarTable[i+6u]));
    float3 up=float3(F(solarTable[i+8u]),F(solarTable[i+9u]),F(solarTable[i+10u]));
    float3 delta=pos-center;
    float hw=F(solarTable[i+3u]),hh=F(solarTable[i+7u]),forward=F(solarTable[i+11u]),lz=dot(delta,sun);
    float lx=dot(delta,right),ly=dot(delta,up);
    if(abs(lx)>hw||abs(ly)>hh||lz<-8000.0||lz>forward)return false;
    if(planetaryAltitudeAt(pos,alt,sun,forward-lz)<=cloudInvRadiiPeak.z+1.0)return false;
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
float planetarySolarT(float3 pos,float alt) {
    float3 sun=cloudSunDirectionAlbedo.xyz;
    float cached; if(solarCache(pos,alt,sun,cached))return cached;
    float lo,hi;
    if(planetaryRootsAt(pos,alt,sun,0.0,lo,hi)&&lo>=0.0&&hi>0.0)return 0.0;
    if(!planetaryRootsAt(pos,alt,sun,cloudInvRadiiPeak.z,lo,hi))return 1.0;
    float a=max(0.0,lo),b=hi,innerLo,innerHi,tau=0.0;
    if(planetaryRootsAt(pos,alt,sun,cloudInvRadiiPeak.y,innerLo,innerHi)){
        tau+=planetarySolarTau(pos,alt,sun,a,min(b,innerLo));
        tau+=planetarySolarTau(pos,alt,sun,max(a,innerHi),b);
    }else tau=planetarySolarTau(pos,alt,sun,a,b);
    return exp(-min(tau,100.0));
}
float3 old3(uint i){return float3(F(history[i]),F(history[i+1u]),F(history[i+2u]));}
bool emptyInterval(float3 ray,float a,float b,bool sky,out uint reason){
    reason=1u;
    if(!sky||b<=a||b>100000.0)return false;
    reason=2u;
    if(F(history[420])!=cloudInvRadiiPeak.x||F(history[431])!=cloudMax.w)return false;
    // Form differences in the old camera frame before measuring length.
    // Keep HLSL arithmetic precise to prevent reassociation at planet scale.
    precise float3 eyeDelta=cloudCenterActive.xyz-old3(416u);
    precise float3 p0=eyeDelta+ray*a,p1=eyeDelta+ray*b;
    precise float3 delta=p0+(p1-p0)*0.5;
    float z=dot(delta,old3(8u));
    reason=3u;if(!(z>0.0))return false;
    float x=dot(delta,old3(12u))/(z*F(history[11])*F(history[15]));
    float y=dot(delta,old3(16u))/(z*F(history[11]));
    reason=4u;if(!(abs(x)<1.0&&abs(y)<1.0))return false;
    uint ix=min(uint((x+1.0)*64.0),127u),iy=min(uint((1.0-y)*36.0),71u);
    uint i=448u+(iy*128u+ix)*7u;
    float radius=F(history[i+6u]);
    reason=5u;if(!(radius>0.0))return false;
    float wind=length(cloudMinExtinction.xyz-old3(424u));
    precise float3 d0=p0-old3(i),d1=p1-old3(i+3u);
    float displacement=max(length(d0),length(d1));
    reason=6u;
    if(!(wind+4.0<radius))return false;
    reason=7u;
    if(!(displacement+wind+4.0<radius))return false;
    reason=8u;return true;
}
bool planetaryInterval(float3 ray,float a,float b,float residualLimit,bool sky,inout uint visited,inout uint accepted,inout uint reason,inout float T,inout float3 scatter) {
    if(b<=a)return false;
    const int samples=64;
    float ds=(b-a)/float(samples);
    ++visited;
    [branch] if(emptyInterval(ray,a,b,sky,reason)){
        ++accepted;
        [loop] for(int i=0;i<samples;++i){
            float left=a+float(i)*ds,right=a+float(i+1)*ds;
            jointSegment(jointFogTau(ray,left,right),0.0,cloudSource.rgb,T,scatter);
        }
        return false;
    }
    float g=cloudSun.w,mu=clamp(dot(ray,cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    [loop] for(int i=0;i<samples;++i){
        float left=a+float(i)*ds,right=a+float(i+1)*ds;
        float t=(left+right)*0.5;
        float3 pos=cloudCenterActive.xyz+ray*t;
        float alt=planetaryAltitudeAt(cloudCenterActive.xyz,cloudMax.x,ray,t);
        float tc=planetaryDensityAt(pos,alt)*cloudMinExtinction.w*ds;
        float3 source=cloudSource.rgb;
        if(tc>0.0&&cloudSource.w>0.5){
            float cachedSolar=planetarySolarT(pos,alt);
            source=cloudSunDirectionAlbedo.w*(source+cloudSun.rgb*cloudLightTransport(phase,cachedSolar));
        }
        jointSegment(jointFogTau(ray,left,right),tc,source,T,scatter);
    }
    return false;
}
float4 planetaryWeather(float3 ray,float path,float3 hdr,bool sky,inout uint visited,inout uint accepted,inout uint reason) {
    float T=1.0;
    float3 scatter=float3(0.0,0.0,0.0);
    float groundLo,groundHi;
    float limit=path;
    // Conservative bound for all remaining cloud, fog and background radiance.
    float g=cloudSun.w,mu=clamp(dot(ray,cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    float3 upper=cloudSource.rgb;
    if(cloudSource.w>0.5)upper=cloudSunDirectionAlbedo.w*(upper+cloudSun.rgb*max(phase,1.0));
    upper=max(max(upper,abs(hdr)),fogSource.rgb);
    float residualLimit=0.00025/max(1.0,max(upper.x,max(upper.y,upper.z)));
    if(cloudMax.x<0.0)limit=0.0;
    else if(planetaryRoots(ray,0.0,groundLo,groundHi)&&groundHi>0.0)
        limit=min(limit,max(0.0,groundLo));
    float a,b;
    float cursor=0.0;
    if(planetaryRoots(ray,cloudInvRadiiPeak.z,a,b)){
        a=max(a,0.0);b=min(b,limit);
        if(b>a){
            float innerLo,innerHi;
            bool inner=planetaryRoots(ray,cloudInvRadiiPeak.y,innerLo,innerHi);
            float firstEnd=inner?min(b,innerLo):b;
            if(firstEnd>a){
                jointSegment(jointFogTau(ray,cursor,a),0.0,float3(0.0,0.0,0.0),T,scatter);
                if(planetaryInterval(ray,a,firstEnd,residualLimit,sky,visited,accepted,reason,T,scatter))return float4(scatter,0.0);
                cursor=firstEnd;
            }
            float secondStart=max(a,innerHi);
            if(inner&&b>secondStart){
                jointSegment(jointFogTau(ray,cursor,secondStart),0.0,float3(0.0,0.0,0.0),T,scatter);
                if(planetaryInterval(ray,secondStart,b,residualLimit,sky,visited,accepted,reason,T,scatter))return float4(scatter,0.0);
                cursor=b;
            }
        }
    }
    jointSegment(jointFogTau(ray,cursor,path),0.0,float3(0.0,0.0,0.0),T,scatter);
    return float4(scatter,T);
}
float4 PSMain(PixelInput input) : SV_TARGET {
    uint w,h;
    sceneHdr.GetDimensions(w,h);
    uint2 rasterDims=uint2(w,h);
    float2 uv=input.position.xy/float2(rasterDims);
    int2 pixel=clamp(int2(uv*float2(w,h)),int2(0,0),int2(w-1,h-1));
    float2 ndc=float2(2*uv.x-1,1-2*uv.y);
    float3 forward=cameraForwardTan.xyz;
    float3 ray=normalize(forward +
        cameraRightAspect.xyz*(ndc.x*cameraForwardTan.w*cameraRightAspect.w) +
        cameraUpSky.xyz*(ndc.y*cameraForwardTan.w));
    float projection=max(dot(ray,forward),0.00001);
    float z=sceneDepth.Load(int3(pixel,0));
    float n=fogDistance.y,f=fogDistance.z;
    float axial=n*f/max(f-z*(f-n),0.00001);
    float4 sceneSample=sceneHdr.Load(int3(pixel,0));
    bool sky=sceneSample.a<cameraUpSky.w;
    float path=sky ? fogSource.w : min(axial/projection,fogSource.w);
    // Isolated finite-support cloud. Clip before marching and stop at
    // opaque depth. Constant independent lighting source for this oracle.
    uint visited=0u,accepted=0u,reason=0u;
    float4 transport=planetaryWeather(ray,path,sceneSample.rgb,sky,visited,accepted,reason);
    return float4(transport.rgb+transport.a*sceneSample.rgb,(cloudDetail.z>=16.0)?float((sky?0u:16u)+4u*visited+accepted+32u*reason):1.0);
}
)BH";
inline constexpr char kPlanetaryHistoryGlsl[]=R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D sceneHdr;
layout(set=0,binding=7) uniform sampler2D sceneDepth;
layout(set=0,binding=8) uniform sampler2D cloudDensityAtlas;
layout(set=0,binding=5,std140) uniform WeatherParams {
    vec4 fogDistance;
    vec4 fogSource;
    vec4 cameraForwardTan;
    vec4 cameraRightAspect;
    vec4 cameraUpSky;
    vec4 fogHeight;
    vec4 fogSun;
    vec4 fogSunDirection;
    vec4 fogLayers[96];
    vec4 cloudCenterActive;
    vec4 cloudInvRadiiPeak;
    vec4 cloudMinExtinction;
    vec4 cloudMax;
    vec4 cloudSource;
    vec4 cloudSun;
    vec4 cloudSunDirectionAlbedo;
    vec4 cloudDetail;
} weather;
// Integrate the actual segment, not a difference of large cumulative
// integrals. Split at the density datum; below it density stays capped.
// Use the lower altitude endpoint and a stable exponential mean to
// avoid overflow on descending rays and cancellation near horizontal.
#define F uintBitsToFloat
layout(std430,set=0,binding=10) readonly buffer SolarOptical {uint solarOptical[];};
layout(std430,set=0,binding=11) readonly buffer SolarTable {uint solarTable[];};
layout(std430,set=0,binding=12) readonly buffer History {uint history[];};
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
    float w=weather.cloudDetail.w;
    if(w<=0.0)return phase*solar;
    return (1.0-w)*phase*solar+w*pow(solar,0.35);
}
float jointFogTau(vec3 ray,float a,float b) {
    int count=min(32,int(weather.fogHeight.w));
    if(count<=0)return 0.0;
    if(count==1&&weather.fogLayers[2].w<=0.5){
        vec4 optical=weather.fogLayers[0];
        float start=max(a,optical.z),end=min(b,optical.w);
        if(end<=start)return 0.0;
        return optical.x*heightIntegral(weather.fogLayers[1].w+ray.y*start,
                                       ray.y,optical.y,end-start);
    }
    // Each participating fog layer uses the same source radiance.
    // Integrate each clipped optical depth on the current cloud segment.
    float tau=0.0;
    for(int i=0;i<count;++i){
        vec4 optical=weather.fogLayers[3*i],lo=weather.fogLayers[3*i+1],hi=weather.fogLayers[3*i+2];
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
void jointSegment(float tf,float tc,vec3 cloudLight,inout float T,inout vec3 scatter) {
    float tau=tf+tc;
    if(tau<=0.0)return;
    float stepT=exp(-min(tau,100.0));
    float weight=T*(tau<0.001?tau*(1.0-0.5*tau):1.0-stepT);
    scatter+=weight*((tf*weather.fogSource.rgb+tc*cloudLight)/tau);
    T*=stepT;
}
bool planetaryRootsAt(vec3 pos,float alt,vec3 ray,float h,out float lo,out float hi) {
    float R=weather.cloudInvRadiiPeak.x;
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
    return planetaryRootsAt(weather.cloudCenterActive.xyz,weather.cloudMax.x,ray,h,lo,hi);
}
float planetaryAltitudeAt(vec3 pos,float alt,vec3 ray,float t) {
    float R=weather.cloudInvRadiiPeak.x;
    return alt+t*(2.0*dot(pos,ray)+t)/max(1.0,length(pos+ray*t)+R+alt);
}
float planetaryDensityAt(vec3 pos,float sampleAlt) {
    float R=weather.cloudInvRadiiPeak.x;
    float radial=length(pos);
    float h=(sampleAlt-weather.cloudInvRadiiPeak.y)/(weather.cloudInvRadiiPeak.z-weather.cloudInvRadiiPeak.y);
    float coverage=weather.cloudMax.w;
    if(h<=0.0||h>=1.0||coverage<=0.0)return 0.0;
    vec3 offset=weather.cloudMinExtinction.xyz;
    float scale=weather.cloudDetail.x;
    vec3 weatherPos=(pos*(R/radial)-offset)/scale;
    vec3 detailPos=(pos-offset)/scale;
    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return weather.cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*cloudGradientNoise(detailPos,8.0));
}
float planetarySolarTau(vec3 pos,float alt,vec3 sun,float a,float b) {
    if(b<=a)return 0.0;
    const int samples=12;
    float ds=(b-a)/float(samples),sum=0.0;
    for(int j=0;j<samples;++j){
        float t=a+(float(j)+0.5)*ds;
        sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));
    }
    return sum*ds*weather.cloudMinExtinction.w;
}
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
    if(alt<=weather.cloudInvRadiiPeak.y||alt>=weather.cloudInvRadiiPeak.z||dot(pos,sun)<0.15*length(pos))return false;
    uint w=solarTable[0],h=solarTable[1],i=4u+4u*w*h;
    vec3 center=vec3(F(solarTable[i]),F(solarTable[i+1u]),F(solarTable[i+2u]));
    vec3 right=vec3(F(solarTable[i+4u]),F(solarTable[i+5u]),F(solarTable[i+6u]));
    vec3 up=vec3(F(solarTable[i+8u]),F(solarTable[i+9u]),F(solarTable[i+10u]));
    vec3 delta=pos-center;
    float hw=F(solarTable[i+3u]),hh=F(solarTable[i+7u]),forward=F(solarTable[i+11u]),lz=dot(delta,sun);
    float lx=dot(delta,right),ly=dot(delta,up);
    if(abs(lx)>hw||abs(ly)>hh||lz<-8000.0||lz>forward)return false;
    if(planetaryAltitudeAt(pos,alt,sun,forward-lz)<=weather.cloudInvRadiiPeak.z+1.0)return false;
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
    vec3 sun=weather.cloudSunDirectionAlbedo.xyz;
    float cached; if(solarCache(pos,alt,sun,cached))return cached;
    float lo,hi;
    if(planetaryRootsAt(pos,alt,sun,0.0,lo,hi)&&lo>=0.0&&hi>0.0)return 0.0;
    if(!planetaryRootsAt(pos,alt,sun,weather.cloudInvRadiiPeak.z,lo,hi))return 1.0;
    float a=max(0.0,lo),b=hi,innerLo,innerHi,tau=0.0;
    if(planetaryRootsAt(pos,alt,sun,weather.cloudInvRadiiPeak.y,innerLo,innerHi)){
        tau+=planetarySolarTau(pos,alt,sun,a,min(b,innerLo));
        tau+=planetarySolarTau(pos,alt,sun,max(a,innerHi),b);
    }else tau=planetarySolarTau(pos,alt,sun,a,b);
    return exp(-min(tau,100.0));
}
vec3 old3(uint i){return vec3(F(history[i]),F(history[i+1u]),F(history[i+2u]));}
bool emptyInterval(vec3 ray,float a,float b,bool sky,out uint reason){
    reason=1u;
    if(!sky||b<=a||b>100000.0)return false;
    reason=2u;
    if(F(history[420])!=weather.cloudInvRadiiPeak.x||F(history[431])!=weather.cloudMax.w)return false;
    // Form differences in the old camera frame before measuring length.
    // Keep HLSL arithmetic precise to prevent reassociation at planet scale.
    vec3 eyeDelta=weather.cloudCenterActive.xyz-old3(416u);
    vec3 p0=eyeDelta+ray*a,p1=eyeDelta+ray*b;
    vec3 delta=p0+(p1-p0)*0.5;
    float z=dot(delta,old3(8u));
    reason=3u;if(!(z>0.0))return false;
    float x=dot(delta,old3(12u))/(z*F(history[11])*F(history[15]));
    float y=dot(delta,old3(16u))/(z*F(history[11]));
    reason=4u;if(!(abs(x)<1.0&&abs(y)<1.0))return false;
    uint ix=min(uint((x+1.0)*64.0),127u),iy=min(uint((1.0-y)*36.0),71u);
    uint i=448u+(iy*128u+ix)*7u;
    float radius=F(history[i+6u]);
    reason=5u;if(!(radius>0.0))return false;
    float wind=length(weather.cloudMinExtinction.xyz-old3(424u));
    vec3 d0=p0-old3(i),d1=p1-old3(i+3u);
    float displacement=max(length(d0),length(d1));
    reason=6u;
    if(!(wind+4.0<radius))return false;
    reason=7u;
    if(!(displacement+wind+4.0<radius))return false;
    reason=8u;return true;
}
bool planetaryInterval(vec3 ray,float a,float b,float residualLimit,bool sky,inout uint visited,inout uint accepted,inout uint reason,inout float T,inout vec3 scatter) {
    if(b<=a)return false;
    const int samples=64;
    float ds=(b-a)/float(samples);
    ++visited;
    if(emptyInterval(ray,a,b,sky,reason)){
        ++accepted;
        for(int i=0;i<samples;++i){
            float left=a+float(i)*ds,right=a+float(i+1)*ds;
            jointSegment(jointFogTau(ray,left,right),0.0,weather.cloudSource.rgb,T,scatter);
        }
        return false;
    }
    float g=weather.cloudSun.w,mu=clamp(dot(ray,weather.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    for(int i=0;i<samples;++i){
        float left=a+float(i)*ds,right=a+float(i+1)*ds;
        float t=(left+right)*0.5;
        vec3 pos=weather.cloudCenterActive.xyz+ray*t;
        float alt=planetaryAltitudeAt(weather.cloudCenterActive.xyz,weather.cloudMax.x,ray,t);
        float tc=planetaryDensityAt(pos,alt)*weather.cloudMinExtinction.w*ds;
        vec3 source=weather.cloudSource.rgb;
        if(tc>0.0&&weather.cloudSource.w>0.5){
            float cachedSolar=planetarySolarT(pos,alt);
            source=weather.cloudSunDirectionAlbedo.w*(source+weather.cloudSun.rgb*cloudLightTransport(phase,cachedSolar));
        }
        jointSegment(jointFogTau(ray,left,right),tc,source,T,scatter);
    }
    return false;
}
vec4 planetaryWeather(vec3 ray,float path,vec3 hdr,bool sky,inout uint visited,inout uint accepted,inout uint reason) {
    float T=1.0;
    vec3 scatter=vec3(0.0);
    float groundLo,groundHi;
    float limit=path;
    // Conservative bound for all remaining cloud, fog and background radiance.
    float g=weather.cloudSun.w,mu=clamp(dot(ray,weather.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    vec3 upper=weather.cloudSource.rgb;
    if(weather.cloudSource.w>0.5)upper=weather.cloudSunDirectionAlbedo.w*(upper+weather.cloudSun.rgb*max(phase,1.0));
    upper=max(max(upper,abs(hdr)),weather.fogSource.rgb);
    float residualLimit=0.00025/max(1.0,max(upper.x,max(upper.y,upper.z)));
    if(weather.cloudMax.x<0.0)limit=0.0;
    else if(planetaryRoots(ray,0.0,groundLo,groundHi)&&groundHi>0.0)
        limit=min(limit,max(0.0,groundLo));
    float a,b;
    float cursor=0.0;
    if(planetaryRoots(ray,weather.cloudInvRadiiPeak.z,a,b)){
        a=max(a,0.0);b=min(b,limit);
        if(b>a){
            float innerLo,innerHi;
            bool inner=planetaryRoots(ray,weather.cloudInvRadiiPeak.y,innerLo,innerHi);
            float firstEnd=inner?min(b,innerLo):b;
            if(firstEnd>a){
                jointSegment(jointFogTau(ray,cursor,a),0.0,vec3(0.0),T,scatter);
                if(planetaryInterval(ray,a,firstEnd,residualLimit,sky,visited,accepted,reason,T,scatter))return vec4(scatter,0.0);
                cursor=firstEnd;
            }
            float secondStart=max(a,innerHi);
            if(inner&&b>secondStart){
                jointSegment(jointFogTau(ray,cursor,secondStart),0.0,vec3(0.0),T,scatter);
                if(planetaryInterval(ray,secondStart,b,residualLimit,sky,visited,accepted,reason,T,scatter))return vec4(scatter,0.0);
                cursor=b;
            }
        }
    }
    jointSegment(jointFogTau(ray,cursor,path),0.0,vec3(0.0),T,scatter);
    return vec4(scatter,T);
}
void main() {
    ivec2 dimensions=textureSize(sceneHdr,0);
    ivec2 rasterDims=dimensions;
    vec2 uv=gl_FragCoord.xy/vec2(rasterDims);
    ivec2 pixel=clamp(ivec2(uv*vec2(dimensions)),ivec2(0),dimensions-1);
    vec2 ndc=vec2(2.0*uv.x-1.0,1.0-2.0*uv.y);
    vec3 forward=weather.cameraForwardTan.xyz;
    vec3 ray=normalize(forward +
        weather.cameraRightAspect.xyz*
            (ndc.x*weather.cameraForwardTan.w*weather.cameraRightAspect.w) +
        weather.cameraUpSky.xyz*(ndc.y*weather.cameraForwardTan.w));
    float projection=max(dot(ray,forward),0.00001);
    float z=texelFetch(sceneDepth,pixel,0).r;
    float n=weather.fogDistance.y,f=weather.fogDistance.z;
    float axial=n*f/max(f-z*(f-n),0.00001);
    vec4 sceneSample=texelFetch(sceneHdr,pixel,0);
    bool sky=sceneSample.a<weather.cameraUpSky.w;
    float path=sky ? weather.fogSource.w :
                      min(axial/projection,weather.fogSource.w);
    uint visited=0u,accepted=0u,reason=0u;
    vec4 transport=planetaryWeather(ray,path,sceneSample.rgb,sky,visited,accepted,reason);
    outColor=vec4(transport.rgb+transport.a*sceneSample.rgb,(weather.cloudDetail.z>=16.0)?float((sky?0u:16u)+4u*visited+accepted+32u*reason):1.0);
}
)BH";
inline constexpr char kPlanetaryHistoryBuildHlsl[]=R"BH(StructuredBuffer<uint> meta : register(t0);
RWByteAddressBuffer history : register(u0);
#define F asfloat
#define U asuint
float cloudGradientNoise(float3 q,float scale) {
    float3 p=q*scale+17.0;
    int3 cell=int3(floor(p));
    float3 f=p-float3(cell);
    float3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum=0.0;
    // Keep the lattice evaluation loop compact for the legacy D3D
    // runtime compiler; avoid forced expansion inside nested ray marches.
    [loop] for(int corner=0;corner<8;++corner) {
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        float3 d=f-float3(x,y,z);
        uint g=h&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float v=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=v*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
bool planetaryRootsAt(float3 pos,float alt,float3 ray,float h,out float lo,out float hi) {
    float R=F(meta[420]);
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
float3 get3(uint i){return float3(F(meta[i]),F(meta[i+1u]),F(meta[i+2u]));}
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint id=tid.x;
    if(id>=9216u)return;
    if(id==0u)for(uint j=0u;j<448u;++j)history.Store(j*4u,meta[j]);
    uint dst=448u+id*7u;
    history.Store((dst+6u)*4u,U(0.0));
    float nx=2.0*(float(id%128u)+0.5)/128.0-1.0,ny=1.0-2.0*(float(id/128u)+0.5)/72.0;
    float3 eye=get3(416u),offset=get3(424u);
    float3 ray=normalize(get3(8u)+get3(12u)*(nx*F(meta[11])*F(meta[15]))+get3(16u)*(ny*F(meta[11])));
    float R=F(meta[420]),alt=F(meta[428]),coverage=F(meta[431]),scale=F(meta[444]);
    if(!(R>=1000000.0&&R<=9000000.0&&scale>=1000.0&&scale<=1000000.0&&coverage>=0.0&&coverage<=0.45&&alt>F(meta[422])+100.0))return;
    float a,b,lo,hi,limit=F(meta[7]);
    if(planetaryRootsAt(eye,alt,ray,0.0,lo,hi)&&hi>0.0)limit=min(limit,max(0.0,lo));
    if(!planetaryRootsAt(eye,alt,ray,F(meta[422]),a,b))return;
    a=max(a,0.0);b=min(b,limit);
    if(planetaryRootsAt(eye,alt,ray,F(meta[421]),lo,hi))b=min(b,lo);
    if(!(b>a&&b<=100000.0))return;
    float3 p0=eye+ray*a,p1=eye+ray*b;
    // Publish geometry before the nested hash loops. FXC's cs_5_0
    // optimizer previously produced corrupt live-out endpoint values.
    // Radius remains zero on every rejected path.
    float3 relative0=ray*a,relative1=ray*b;
    history.Store3(dst*4u,U(relative0));
    history.Store3((dst+3u)*4u,U(relative1));
    float radius=1000000.0;
    for(uint j=0u;j<64u;++j){
        float3 p=p0+(p1-p0)*((float(j)+0.5)/64.0);
        float r=length(p);if(!(r>=R))return;
        float3 q=(p*(R/r)-offset)/scale;
        if(!(length(q)<=1024.0))return;
        float pattern=0.7*cloudGradientNoise(q,1.0)+0.3*cloudGradientNoise(q,3.0);
        float margin=1.0-coverage-pattern-0.005;
        if(!(margin>0.0))return;
        radius=min(radius,margin*scale/12.8);
    }
    history.Store((dst+6u)*4u,U(max(0.0,radius-4.0)));
}
)BH";
inline constexpr char kPlanetaryHistoryBuildGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Meta {uint meta[];};
layout(std430,set=0,binding=1) buffer History {uint history[];};
#define F uintBitsToFloat
#define U floatBitsToUint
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
bool planetaryRootsAt(vec3 pos,float alt,vec3 ray,float h,out float lo,out float hi) {
    float R=F(meta[420]);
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
vec3 get3(uint i){return vec3(F(meta[i]),F(meta[i+1u]),F(meta[i+2u]));}
void main() {
    uint id=gl_GlobalInvocationID.x;
    if(id>=9216u)return;
    if(id==0u)for(uint j=0u;j<448u;++j)history[j]=meta[j];
    uint dst=448u+id*7u;
    history[dst+6u]=U(0.0);
    float nx=2.0*(float(id%128u)+0.5)/128.0-1.0,ny=1.0-2.0*(float(id/128u)+0.5)/72.0;
    vec3 eye=get3(416u),offset=get3(424u);
    vec3 ray=normalize(get3(8u)+get3(12u)*(nx*F(meta[11])*F(meta[15]))+get3(16u)*(ny*F(meta[11])));
    float R=F(meta[420]),alt=F(meta[428]),coverage=F(meta[431]),scale=F(meta[444]);
    if(!(R>=1000000.0&&R<=9000000.0&&scale>=1000.0&&scale<=1000000.0&&coverage>=0.0&&coverage<=0.45&&alt>F(meta[422])+100.0))return;
    float a,b,lo,hi,limit=F(meta[7]);
    if(planetaryRootsAt(eye,alt,ray,0.0,lo,hi)&&hi>0.0)limit=min(limit,max(0.0,lo));
    if(!planetaryRootsAt(eye,alt,ray,F(meta[422]),a,b))return;
    a=max(a,0.0);b=min(b,limit);
    if(planetaryRootsAt(eye,alt,ray,F(meta[421]),lo,hi))b=min(b,lo);
    if(!(b>a&&b<=100000.0))return;
    vec3 p0=eye+ray*a,p1=eye+ray*b;
    // Publish geometry before the nested hash loops. FXC's cs_5_0
    // optimizer previously produced corrupt live-out endpoint values.
    // Radius remains zero on every rejected path.
    vec3 relative0=ray*a,relative1=ray*b;
    history[dst]=U(relative0.x);history[dst+1u]=U(relative0.y);history[dst+2u]=U(relative0.z);
    history[dst+3u]=U(relative1.x);history[dst+4u]=U(relative1.y);history[dst+5u]=U(relative1.z);
    float radius=1000000.0;
    for(uint j=0u;j<64u;++j){
        vec3 p=p0+(p1-p0)*((float(j)+0.5)/64.0);
        float r=length(p);if(!(r>=R))return;
        vec3 q=(p*(R/r)-offset)/scale;
        if(!(length(q)<=1024.0))return;
        float pattern=0.7*cloudGradientNoise(q,1.0)+0.3*cloudGradientNoise(q,3.0);
        float margin=1.0-coverage-pattern-0.005;
        if(!(margin>0.0))return;
        radius=min(radius,margin*scale/12.8);
    }
    history[dst+6u]=U(max(0.0,radius-4.0));
}
)BH";
}
