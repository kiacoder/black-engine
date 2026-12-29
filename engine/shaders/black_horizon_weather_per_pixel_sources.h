#pragma once
// H3.6B-008: perspective-correct per-pixel analytic exponential height fog.
// HDR input t3, params b5, shader-readable forward-Z D32 t7.
// Experimental scene HDR alpha is an explicit opaque-coverage marker:
// clear/sky = 0; opaque geometry = 1. The background RGB-only pipeline
// preserves alpha=0. No forward-Z=1 sky guess is needed.
namespace black::horizon::shaders {
inline constexpr char kWeatherPerPixelHlsl[] = R"BH(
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
// Camera-relative AABB, ray origin is zero. Parallel rays are handled
// without multiplying an infinite reciprocal by zero.
bool clipFogAxis(float direction,float lo,float hi,inout float start,inout float end) {
    if(abs(direction)<1.0e-12) return lo<=0.0 && hi>=0.0;
    float a=lo/direction,b=hi/direction;
    start=max(start,min(a,b));
    end=min(end,max(a,b));
    return end>start;
}
// Integrate solar extinction through the same bounded density field.
// At each view sample, march toward the Sun until leaving the cloud AABB.
float cloudLobe(float3 q,float3 center,float3 radius) {
    float3 v=(q-center)/radius;
    float e=max(0.0,1.0-dot(v,v));
    return e*e;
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
float cloudDetailEnvelope(float3 q,float base) {
    float detail=cloudDetail.y;
    if(detail<=0.0||base<=0.0)return base;
    float broad=cloudGradientNoise(q,3.5);
    float fine=cloudGradientNoise(q,9.0);
    float erosion=0.22*detail*(0.7*(1.0-broad)+0.3*(1.0-fine));
    float shaped=clamp((sqrt(base)-erosion)/(1.0-erosion),0.0,1.0);
    float result=clamp(shaped*(0.65+0.35*broad+0.15*fine)*1.5,0.0,1.0);
    return base+(result-base)*detail;
}
float cloudCellularF1(float3 q) {
    float3 p=q*4.5+17.0;
    int3 cell=int3(floor(p));
    float3 f=p-float3(cell);
    float best=2.0;
    [loop] for(int i=0;i<27;++i) {
        int3 offset=int3(i%3-1,(i/3)%3-1,i/9-1);
        int3 c=cell+offset;
        uint h=uint(c.x)*73856093u ^ uint(c.y)*19349663u ^ uint(c.z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        float3 d=float3(offset)+0.375+0.25*float3(h&255u,(h>>8)&255u,(h>>16)&255u)/255.0-f;
        best=min(best,dot(d,d));
    }
    return sqrt(best);
}
float cloudCellularEnvelope(float3 q,float base) {
    float strength=cloudDetail.z;
    if(strength<=0.0||base<=0.0)return base;
    float puff=clamp(1.0-cloudCellularF1(q),0.0,1.0);
    float threshold=0.16+0.20*(1.0-puff);
    float shaped=clamp((sqrt(base)-threshold)/(1.0-threshold),0.0,1.0);
    float dense=clamp(shaped*(0.65+1.1*puff),0.0,1.0);
    return base+(dense-base)*strength;
}
float cloudLightTransport(float phase,float solar) {
    float w=cloudDetail.w;
    if(w<=0.0)return phase*solar;
    return (1.0-w)*phase*solar+w*pow(solar,0.35);
}
float cloudCachedEnvelope(float3 q) {
    if(any(abs(q)>=1.0))return 0.0;
    float3 p=(q*0.5+0.5)*191.0;
    int z0=int(floor(p.z)),z1=min(z0+1,191);
    float2 uv0=(float2(z0%12,z0/12)*192.0+p.xy+0.5)/float2(2304,3072);
    float2 uv1=(float2(z1%12,z1/12)*192.0+p.xy+0.5)/float2(2304,3072);
    // Linear reconstruction commutes with bilinear filtering of RG.
    float2 rg=lerp(cloudDensityAtlas.SampleLevel(cloudDensitySampler,uv0,0).rg,
                   cloudDensityAtlas.SampleLevel(cloudDensitySampler,uv1,0).rg,frac(p.z));
    return dot(rg,float2(256.0,1.0))/257.0;
}
// Four original view midpoints lie in one convex macrocell. Its halo
// includes all trilinear contributors, so a zero occupancy means no density.
bool cloudEmptyFour(float3 ray,float start,float ds,int i) {
    if(fogSunDirection.w<1.5||cloudCenterActive.w<2.5)return false;
    float3 q0=(ray*(start+(float(i)+0.5)*ds)-cloudCenterActive.xyz)*cloudInvRadiiPeak.xyz;
    float3 q1=(ray*(start+(float(i)+3.5)*ds)-cloudCenterActive.xyz)*cloudInvRadiiPeak.xyz;
    if(any(abs(q0)>=1.0)||any(abs(q1)>=1.0))return false;
    int3 a=int3(floor((q0*0.5+0.5)*191.0/16.0));
    int3 b=int3(floor((q1*0.5+0.5)*191.0/16.0));
    if(any(a!=b))return false;
    int3 node=a*16;
    int2 pixel=int2((node.z%12)*192+node.x,(node.z/12)*192+node.y);
    return cloudDensityAtlas.Load(int3(pixel,0)).b==0.0;
}
float cloudEnvelope(float3 q) {
    if(cloudCenterActive.w>2.5)return cloudCachedEnvelope(q);
    float e=max(0.0,1.0-dot(q,q));
    float base=e*e;
    float baseMask=1.0;
    if(cloudMax.w>0.5 && cloudDetail.x>0.0) {
        float emptyC=1.0-cloudLobe(q,float3(0,-.33,0),float3(.87,.48,.78));
        emptyC*=1.0-cloudLobe(q,float3(-.49,-.14,.06),float3(.46,.49,.56));
        emptyC*=1.0-cloudLobe(q,float3(.48,-.18,-.04),float3(.49,.50,.58));
        emptyC*=1.0-cloudLobe(q,float3(-.25,.29,.08),float3(.56,.65,.53));
        emptyC*=1.0-cloudLobe(q,float3(.35,.12,-.15),float3(.48,.58,.53));
        emptyC*=1.0-cloudLobe(q,float3(-.10,.57,-.08),float3(.38,.40,.40));
        emptyC*=1.0-cloudLobe(q,float3(.11,-.02,.44),float3(.49,.51,.51));
        float u=clamp((q.y+0.67)/0.14,0.0,1.0);
        baseMask=1.0-cloudDetail.x+cloudDetail.x*u*u*(3.0-2.0*u);
        base=base+(1.0-emptyC-base)*cloudDetail.x;
    } else if(cloudDetail.x<=0.0){
        // Smooth provider: retain base.
    } else {
    float empty=1.0-cloudLobe(q,float3(0,-.12,0),float3(.69,.63,.72));
    empty*=1.0-cloudLobe(q,float3(-.46,.03,.10),float3(.53,.49,.58));
    empty*=1.0-cloudLobe(q,float3(.45,-.08,-.12),float3(.54,.55,.59));
    empty*=1.0-cloudLobe(q,float3(-.08,.43,-.16),float3(.47,.56,.49));
    empty*=1.0-cloudLobe(q,float3(.14,-.25,.46),float3(.48,.48,.53));
    empty*=1.0-cloudLobe(q,float3(.25,.28,-.42),float3(.42,.46,.57));
        base=base+(1.0-empty-base)*cloudDetail.x;
    }
    return baseMask*cloudCellularEnvelope(q,cloudDetailEnvelope(q,base));
}
float cloudSolarT(float3 samplePos) {
    if(all(cloudSun.rgb==0.0)||cloudSunDirectionAlbedo.w==0.0)return 1.0;
    float3 sun=cloudSunDirectionAlbedo.xyz;
    float start=0.0,end=100000.0;
    float3 lo=cloudMinExtinction.xyz-samplePos,hi=cloudMax.xyz-samplePos;
    if(!clipFogAxis(sun.x,lo.x,hi.x,start,end))return 1.0;
    if(!clipFogAxis(sun.y,lo.y,hi.y,start,end))return 1.0;
    if(!clipFogAxis(sun.z,lo.z,hi.z,start,end))return 1.0;
    int samples=(cloudCenterActive.w==2.0||cloudCenterActive.w==4.0)?12:24;
    float ds=(end-start)/float(samples),sum=0.0;
    [loop] for(int j=0;j<samples;++j) {
        float3 q=(samplePos+sun*(start+(float(j)+0.5)*ds)-cloudCenterActive.xyz)*
            cloudInvRadiiPeak.xyz;
        sum+=cloudEnvelope(q);
    }
    return exp(-min(100.0,sum*ds*cloudInvRadiiPeak.w*cloudMinExtinction.w));
}
// Joint slice: a single unbounded height fog layer and one cloud.
// Exact fog optical depth for each interval; cloud density sampled at
// midpoint. Source weighting is by extinction, not alpha overlay order.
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
// Nonnegative source and background bound: residual radiance <= T * bound.
// Solar transport is bounded by max(phase,1) for all solar T in [0,1].
float cloudResidualLimit(float3 hdr,float phase,bool joint) {
    if(fmod(fogSunDirection.w,2.0)<0.5)return 0.0;
    float3 source=cloudSource.rgb;
    if(cloudSource.w>0.5)
        source=cloudSunDirectionAlbedo.w*(source+cloudSun.rgb*max(phase,1.0));
    float3 bound=max(abs(hdr),source);
    if(joint)bound=max(bound,fogSource.rgb);
    return 0.00025/max(1.0,max(bound.x,max(bound.y,bound.z)));
}
float3 jointWeather(float3 ray,float path,float3 hdr) {
    float start=0.0,end=path;
    bool hit=!any(cloudMinExtinction.xyz>cloudMax.xyz);
    if(hit)hit=clipFogAxis(ray.x,cloudMinExtinction.x,cloudMax.x,start,end);
    if(hit)hit=clipFogAxis(ray.y,cloudMinExtinction.y,cloudMax.y,start,end);
    if(hit)hit=clipFogAxis(ray.z,cloudMinExtinction.z,cloudMax.z,start,end);
    float T=1.0;
    float3 scatter=float3(0.0,0.0,0.0);
    if(!hit) {
        jointSegment(jointFogTau(ray,0.0,path),0.0,float3(0.0,0.0,0.0),T,scatter);
        return T*hdr+scatter;
    }
    jointSegment(jointFogTau(ray,0.0,start),0.0,float3(0.0,0.0,0.0),T,scatter);
    float ds=(end-start)/64.0;
    float g=cloudSun.w;
    float mu=clamp(dot(ray,cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu;
    float phase=(1.0-g*g)/(den*sqrt(den));
    float residualLimit=cloudResidualLimit(hdr,phase,true);
    [loop] for(int i=0;i<64;++i) {
        if(residualLimit>0.0 && T<=residualLimit)return scatter;
        if((i%4)==0 && cloudEmptyFour(ray,start,ds,i)){
            jointSegment(jointFogTau(ray,start+float(i)*ds,start+float(i+4)*ds),0.0,float3(0.0,0.0,0.0),T,scatter);
            i+=3;continue;
        }
        float a=start+float(i)*ds,b=start+float(i+1)*ds;
        float3 samplePos=ray*((a+b)*0.5);
        float3 q=(samplePos-cloudCenterActive.xyz)*cloudInvRadiiPeak.xyz;
        float tc=max(0.0,cloudEnvelope(q))*cloudInvRadiiPeak.w*cloudMinExtinction.w*ds;
        float3 light=cloudSource.rgb;
        if(tc>0.0 && cloudSource.w>0.5)
            light=cloudSunDirectionAlbedo.w*(light+cloudSun.rgb*cloudLightTransport(phase,cloudSolarT(samplePos)));
        jointSegment(jointFogTau(ray,a,b),tc,light,T,scatter);
    }
    jointSegment(jointFogTau(ray,end,path),0.0,float3(0.0,0.0,0.0),T,scatter);
    return T*hdr+scatter;
}
// VQ015: stable shell geometry using CPU camera altitude, not subtraction
// of two large squared radii. The original local cloud ABI is unchanged.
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
// VQ022: share the six axis hash products across all eight lattice
// corners. Keep exact integer wraparound, corner IDs and accumulation order.
float planetaryCornerHashNoise(float3 q,float scale){
    float3 p=q*scale+17.0;
    int3 cell=int3(floor(p));
    float3 f=p-float3(cell);
    float3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    uint x0=uint(cell.x)*73856093u,x1=x0+73856093u;
    uint y0=uint(cell.y)*19349663u,y1=y0+19349663u;
    uint z0=uint(cell.z)*83492791u,z1=z0+83492791u;
    uint4 xy=uint4(x0^y0,x1^y0,x0^y1,x1^y1);
    uint4 lo=xy^z0,hi=xy^z1;
    lo^=lo>>16;lo*=0x7feb352du;lo^=lo>>15;
    hi^=hi>>16;hi*=0x7feb352du;hi^=hi>>15;
    float sum=0.0;
    [loop] for(int corner=0;corner<8;++corner){
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        uint g=(z==0?lo[corner&3]:hi[corner&3])&15u;
        float3 d=f-float3(x,y,z);
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float value=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=value*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
float planetaryNoise(float3 q,float scale){
    if(cloudDetail.z>=3.5)return planetaryCornerHashNoise(q,scale);
    return cloudGradientNoise(q,scale);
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
    float mask;
    if(fmod(cloudDetail.z,2.0)>0.5){
        // Bound the contribution of the uncomputed octave; no approximation.
        mask=1.0;
        if(coverage<1.0){
            float lower=0.7*planetaryNoise(weatherPos,1.0);
            float edge=1.0-coverage,width=max(0.05,coverage*0.3);
            if(lower+0.3<edge-0.00001)return 0.0;
            if(lower<edge+width+0.00001){
                float pattern=lower+0.3*planetaryNoise(weatherPos,3.0);
                mask=smoothstep(0.0,1.0,(pattern-edge)/width);
                if(mask==0.0)return 0.0;
            }
        }
    }else{
        float pattern=0.7*planetaryNoise(weatherPos,1.0)+0.3*planetaryNoise(weatherPos,3.0);
        mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    }
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*planetaryNoise(detailPos,8.0));
}
// VQ020: exact lattice gradient IDs, packed into 32 bits. A ray can
// cross many density samples inside one lattice cell; only hash on a miss.
struct PlanetaryLatticeCache {
    int3 cell;
    uint ids;
    bool valid;
};
PlanetaryLatticeCache planetaryEmptyLattice(){
    PlanetaryLatticeCache c;
    c.cell=int3(0,0,0);c.ids=0u;c.valid=false;return c;
}
float planetaryCachedNoise(float3 q,float scale,inout PlanetaryLatticeCache cache){
    float3 p=q*scale+17.0;
    int3 cell=int3(floor(p));
    float3 f=p-float3(cell);
    float3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    if(!cache.valid||any(cache.cell!=cell)){
        uint ids=0u;
        [loop] for(int corner=0;corner<8;++corner){
            int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
            uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
            h^=h>>16;h*=0x7feb352du;h^=h>>15;
            ids|=(h&15u)<<uint(corner*4);
        }
        cache.cell=cell;cache.ids=ids;cache.valid=true;
    }
    float sum=0.0;
    [loop] for(int corner=0;corner<8;++corner){
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        float3 d=f-float3(x,y,z);
        uint g=(cache.ids>>uint(corner*4))&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float value=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=value*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
float planetaryDensityCached(float3 pos,float sampleAlt,inout PlanetaryLatticeCache c1,inout PlanetaryLatticeCache c3,inout PlanetaryLatticeCache c8){
    if(fmod(cloudDetail.z,4.0)<1.5||cloudDetail.z>=3.5)return planetaryDensityAt(pos,sampleAlt);
    float R=cloudInvRadiiPeak.x;
    float radial=length(pos);
    float h=(sampleAlt-cloudInvRadiiPeak.y)/(cloudInvRadiiPeak.z-cloudInvRadiiPeak.y);
    float coverage=cloudMax.w;
    if(h<=0.0||h>=1.0||coverage<=0.0)return 0.0;
    float3 offset=cloudMinExtinction.xyz;
    float scale=cloudDetail.x;
    float3 weatherPos=(pos*(R/radial)-offset)/scale;
    float3 detailPos=(pos-offset)/scale;
    float pattern=0.7*planetaryCachedNoise(weatherPos,1.0,c1)+0.3*planetaryCachedNoise(weatherPos,3.0,c3);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*planetaryCachedNoise(detailPos,8.0,c8));
}
float planetarySolarTau(float3 pos,float alt,float3 sun,float a,float b) {
    if(b<=a)return 0.0;
    int samples=cloudMax.y>0.5?4:12;
    float ds=(b-a)/float(samples),sum=0.0;
    PlanetaryLatticeCache c1=planetaryEmptyLattice(),c3=planetaryEmptyLattice(),c8=planetaryEmptyLattice();
    [loop] for(int j=0;j<samples;++j){
        float t=a+(float(j)+0.5)*ds;
        sum+=planetaryDensityCached(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t),c1,c3,c8);
    }
    return sum*ds*cloudMinExtinction.w;
}
// Antiderivative of the exact piecewise vertical envelope: smooth base,
// flat middle, smooth top. Integral over the entire layer is 0.76.
float planetaryVerticalPrimitive(float h) {
    h=clamp(h,0.0,1.0);
    if(h<0.18){float u=h/0.18;return 0.18*u*u*u*(1.0-0.5*u);}
    if(h<=0.70)return h-0.09;
    float u=(1.0-h)/0.30;
    return 0.76-0.30*u*u*u*(1.0-0.5*u);
}
float planetaryWeightedSolarT(float3 pos,float alt,float3 sun,float end,float mu) {
    float thickness=cloudInvRadiiPeak.z-cloudInvRadiiPeak.y;
    float h0=clamp((alt-cloudInvRadiiPeak.y)/thickness,0.0,1.0);
    // Evaluate horizontal structure at the interval midpoint, then integrate
    // the vertical envelope analytically rather than sampling its ramps.
    float t=0.5*end;
    float h=clamp((planetaryAltitudeAt(pos,alt,sun,t)-cloudInvRadiiPeak.y)/thickness,0.0,1.0);
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    float factor=planetaryDensityAt(pos+sun*t,cloudInvRadiiPeak.y+h*thickness)/max(vertical,1.0e-6);
    float tau=factor*thickness/mu*(0.76-planetaryVerticalPrimitive(h0))*cloudMinExtinction.w;
    return exp(-min(tau,100.0));
}
float planetarySolarT(float3 pos,float alt) {
    float3 sun=cloudSunDirectionAlbedo.xyz;
    float lo,hi;
    // An outward ray cannot intersect smaller concentric spheres.
    bool outward=fmod(cloudDetail.z,2.0)>0.5&&dot(pos,sun)>0.001*length(pos);
    if(!outward&&planetaryRootsAt(pos,alt,sun,0.0,lo,hi)&&lo>=0.0&&hi>0.0)return 0.0;
    if(!planetaryRootsAt(pos,alt,sun,cloudInvRadiiPeak.z,lo,hi))return 1.0;
    float a=max(0.0,lo),b=hi,innerLo,innerHi,tau=0.0;
    // Only outward, short horizontal excursions: near-horizon and
    // ground-intersecting rays always retain the full shell quadrature.
    float mu=dot(pos,sun)/length(pos);
    if(cloudMax.y>0.5&&cloudMax.z>0.5&&mu>=0.5&&a==0.0&&b>0.0&&
       b*sqrt(max(0.0,1.0-mu*mu))<=0.4*cloudDetail.x)
        return planetaryWeightedSolarT(pos,alt,sun,b,mu);
    if(!outward&&planetaryRootsAt(pos,alt,sun,cloudInvRadiiPeak.y,innerLo,innerHi)){
        tau+=planetarySolarTau(pos,alt,sun,a,min(b,innerLo));
        tau+=planetarySolarTau(pos,alt,sun,max(a,innerHi),b);
    }else tau=planetarySolarTau(pos,alt,sun,a,b);
    return exp(-min(tau,100.0));
}
bool planetaryInterval(float3 ray,float a,float b,float residualLimit,inout float T,inout float3 scatter) {
    if(b<=a)return false;
    bool fast=cloudMax.y>0.5;
    // Short rays need fewer samples; reserve more for long grazing paths.
    int samples=fast?int(clamp(ceil((b-a)/max(100.0,cloudDetail.x/8.0)),24.0,48.0)):64;
    float ds=(b-a)/float(samples);
    float g=cloudSun.w,mu=clamp(dot(ray,cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    float cachedSolar=1.0;
    int lastSolar=-4;
    PlanetaryLatticeCache c1=planetaryEmptyLattice(),c3=planetaryEmptyLattice(),c8=planetaryEmptyLattice();
    [loop] for(int i=0;i<samples;++i){
        if(fast&&T<=residualLimit)return true;
        float left=a+float(i)*ds,right=a+float(i+1)*ds;
        float t=(left+right)*0.5;
        float3 pos=cloudCenterActive.xyz+ray*t;
        float alt=planetaryAltitudeAt(cloudCenterActive.xyz,cloudMax.x,ray,t);
        float tc=planetaryDensityCached(pos,alt,c1,c3,c8)*cloudMinExtinction.w*ds;
        float3 source=cloudSource.rgb;
        if(tc>0.0&&cloudSource.w>0.5){
            // Reuse sunlight across adjacent samples only while spatially close.
            // Long grazing rays refresh every sample instead of smearing shadows.
            int stride=fast&&ds<=cloudDetail.x/16.0?2:1;
            if(!fast||i-lastSolar>=stride){
                if(fmod(cloudDetail.z,2.0)>0.5&&max(cloudSun.x,max(cloudSun.y,cloudSun.z))==0.0)
                    cachedSolar=1.0;
                else cachedSolar=planetarySolarT(pos,alt);
                lastSolar=i;
            }
            source=cloudSunDirectionAlbedo.w*(source+cloudSun.rgb*cloudLightTransport(phase,cachedSolar));
        }
        jointSegment(jointFogTau(ray,left,right),tc,source,T,scatter);
    }
    return false;
}
float4 planetaryWeather(float3 ray,float path,float3 hdr) {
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
                if(planetaryInterval(ray,a,firstEnd,residualLimit,T,scatter))return float4(scatter,0.0);
                cursor=firstEnd;
            }
            float secondStart=max(a,innerHi);
            if(inner&&b>secondStart){
                jointSegment(jointFogTau(ray,cursor,secondStart),0.0,float3(0.0,0.0,0.0),T,scatter);
                if(planetaryInterval(ray,secondStart,b,residualLimit,T,scatter))return float4(scatter,0.0);
                cursor=b;
            }
        }
    }
    jointSegment(jointFogTau(ray,cursor,path),0.0,float3(0.0,0.0,0.0),T,scatter);
    return float4(scatter,T);
}
bool planetaryReconstruct(float2 uv,int2 dims,out float4 transport){
    float2 coord=uv*float2(dims)-0.5;
    int2 base=int2(floor(coord));
    float2 f=frac(coord);
    transport=float4(0.0,0.0,0.0,0.0);
    [unroll] for(int j=0;j<4;++j){
        int x=j&1,y=(j>>1)&1;
        int2 pixel=clamp(base+int2(x,y),int2(0,0),dims-1);
        float4 value=cloudDensityAtlas.Load(int3(pixel,0));
        // An opaque representative cannot supply sky transport. Fall back
        // to exact full-resolution integration at silhouette boundaries.
        if(value.a<0.0)return false;
        float weight=(x!=0?f.x:1.0-f.x)*(y!=0?f.y:1.0-f.y);
        transport+=weight*value;
    }
    return true;
}
float4 PSMain(PixelInput input) : SV_TARGET {
    uint w,h;
    sceneHdr.GetDimensions(w,h);
    uint tw,th;
    cloudDensityAtlas.GetDimensions(tw,th);
    bool split=cloudCenterActive.w==5.0&&cloudDetail.y>1.5;
    bool reconstruct=split&&(tw!=w||th!=h);
    bool transportOnly=split&&!reconstruct;
    uint2 rasterDims=transportOnly?(uint2(w,h)+1)/2:uint2(w,h);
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
    if(cloudCenterActive.w==5.0){
        if(transportOnly&&!sky)return float4(0,0,0,-1);
        float4 transport;
        if(!(reconstruct&&sky&&planetaryReconstruct(uv,int2(tw,th),transport)))
            transport=planetaryWeather(ray,path,transportOnly?float3(65504.0,65504.0,65504.0):sceneSample.rgb);
        return transportOnly?transport:float4(transport.rgb+transport.a*sceneSample.rgb,1);
    }
    if(cloudCenterActive.w>0.5 && fogHeight.w>0.5)
        return float4(jointWeather(ray,path,sceneSample.rgb),1);
    if(cloudCenterActive.w>0.5) {
        float start=0.0,end=path;
        if(any(cloudMinExtinction.xyz>cloudMax.xyz))return float4(sceneSample.rgb,1);
        if(!clipFogAxis(ray.x,cloudMinExtinction.x,cloudMax.x,start,end))
            return float4(sceneSample.rgb,1);
        if(!clipFogAxis(ray.y,cloudMinExtinction.y,cloudMax.y,start,end))
            return float4(sceneSample.rgb,1);
        if(!clipFogAxis(ray.z,cloudMinExtinction.z,cloudMax.z,start,end))
            return float4(sceneSample.rgb,1);
        float ds=(end-start)/64.0;
        if(cloudSource.w>0.5) {
            float T=1.0;
            float3 scatter=0.0;
            float g=cloudSun.w;
            float mu=clamp(dot(ray,cloudSunDirectionAlbedo.xyz),-1.0,1.0);
            float den=1.0+g*g-2.0*g*mu;
            float phase=(1.0-g*g)/(den*sqrt(den));
            float residualLimit=cloudResidualLimit(sceneSample.rgb,phase,false);
            [loop] for(int i=0;i<64;++i) {
                if(residualLimit>0.0 && T<=residualLimit)return float4(scatter,1);
                if((i%4)==0 && cloudEmptyFour(ray,start,ds,i)){i+=3;continue;}
                float3 samplePos=ray*(start+(float(i)+0.5)*ds);
                float3 q=(samplePos-cloudCenterActive.xyz)*cloudInvRadiiPeak.xyz;
                float rho=cloudEnvelope(q);
                if(rho<=0.0)continue;
                float tau=rho*cloudInvRadiiPeak.w*cloudMinExtinction.w*ds;
                float stepT=exp(-min(tau,100.0));
                float weight=T*(tau<0.001?tau*(1.0-0.5*tau):1.0-stepT);
                float solar=cloudSolarT(samplePos);
                float3 source=cloudSunDirectionAlbedo.w*
                    (cloudSource.rgb+cloudSun.rgb*cloudLightTransport(phase,solar));
                scatter+=weight*source;
                T*=stepT;
            }
            return float4(T*sceneSample.rgb+scatter,1);
        }
        float sum=0.0;
        [loop] for(int i=0;i<64;++i) {
            if((i%4)==0 && cloudEmptyFour(ray,start,ds,i)){i+=3;continue;}
            float3 q=(ray*(start+(float(i)+0.5)*ds)-cloudCenterActive.xyz)*
                cloudInvRadiiPeak.xyz;
            sum+=cloudEnvelope(q);
        }
        float T=exp(-min(100.0,sum*ds*cloudInvRadiiPeak.w*cloudMinExtinction.w));
        return float4(T*sceneSample.rgb+(1.0-T)*cloudSource.rgb,1);
    }
    float segment=max(path-fogDistance.w,0.0);
    float integral=heightIntegral(fogHeight.y+ray.y*fogDistance.w,
                                  ray.y,fogHeight.x,segment);
    float tau=max(fogDistance.x,0.0)*integral;
    if(fogHeight.z>0.5) {
        tau=0.0;
        [loop] for(int i=0;i<min(32,int(fogHeight.w));++i) {
            float4 optical=fogLayers[3*i];
            float4 lo=fogLayers[3*i+1],hi=fogLayers[3*i+2];
            float start=optical.z,end=min(path,optical.w);
            if(end<=start || optical.x<=0.0) continue;
            // HLSL logical operators do not guarantee short circuit.
            // Never call the mutating slab clip for an unbounded layer.
            if(hi.w>0.5) {
                if(!clipFogAxis(ray.x,lo.x,hi.x,start,end))continue;
                if(!clipFogAxis(ray.y,lo.y,hi.y,start,end))continue;
                if(!clipFogAxis(ray.z,lo.z,hi.z,start,end))continue;
            }
            tau+=optical.x*heightIntegral(lo.w+ray.y*start,ray.y,optical.y,end-start);
            if(tau>=100.0)break;
        }
    }
    float transmittance=exp(-min(100.0,tau));
    float3 color=sceneSample.rgb;
    float g=fogSun.w;
    float mu=clamp(dot(ray,fogSunDirection.xyz),-1.0,1.0);
    float denom=max(1.0+g*g-2.0*g*mu,0.0001);
    float phase=(1.0-g*g)/(denom*sqrt(denom));
    float3 source=fogSource.rgb+fogSun.rgb*phase;
    return float4(transmittance*color+(1.0-transmittance)*source,1.0);
}
)BH";

// Exact isolated constant-light ellipsoid/no-medium specialization.
// D3D12 software and hardware drivers need not JIT the unrelated planetary,
// joint media, procedural noise and solar transport paths for these frames.
inline constexpr char kWeatherSimpleHlsl[] = R"BH(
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
bool clipFogAxis(float direction,float lo,float hi,inout float start,inout float end) {
    if(abs(direction)<1.0e-12) return lo<=0.0 && hi>=0.0;
    float a=lo/direction,b=hi/direction;
    start=max(start,min(a,b));
    end=min(end,max(a,b));
    return end>start;
}
float4 PSMain(PixelInput input) : SV_TARGET {
    uint w,h;
    sceneHdr.GetDimensions(w,h);
    float2 uv=input.position.xy/float2(w,h);
    int2 pixel=clamp(int2(uv*float2(w,h)),int2(0,0),int2(w-1,h-1));
    float4 sceneSample=sceneHdr.Load(int3(pixel,0));
    // No participating fog or cloud: retain the universal output alpha.
    if(cloudCenterActive.w==0.0)return float4(sceneSample.rgb,1);
    float2 ndc=float2(2*uv.x-1,1-2*uv.y);
    float3 forward=cameraForwardTan.xyz;
    float3 ray=normalize(forward +
        cameraRightAspect.xyz*(ndc.x*cameraForwardTan.w*cameraRightAspect.w) +
        cameraUpSky.xyz*(ndc.y*cameraForwardTan.w));
    float projection=max(dot(ray,forward),0.00001);
    float z=sceneDepth.Load(int3(pixel,0));
    float n=fogDistance.y,f=fogDistance.z;
    float axial=n*f/max(f-z*(f-n),0.00001);
    float path=sceneSample.a<cameraUpSky.w ? fogSource.w : min(axial/projection,fogSource.w);
    float start=0.0,end=path;
    if(any(cloudMinExtinction.xyz>cloudMax.xyz))return float4(sceneSample.rgb,1);
    if(!clipFogAxis(ray.x,cloudMinExtinction.x,cloudMax.x,start,end))return float4(sceneSample.rgb,1);
    if(!clipFogAxis(ray.y,cloudMinExtinction.y,cloudMax.y,start,end))return float4(sceneSample.rgb,1);
    if(!clipFogAxis(ray.z,cloudMinExtinction.z,cloudMax.z,start,end))return float4(sceneSample.rgb,1);
    float ds=(end-start)/64.0;
    float sum=0.0;
    [loop] for(int i=0;i<64;++i) {
        float3 q=(ray*(start+(float(i)+0.5)*ds)-cloudCenterActive.xyz)*cloudInvRadiiPeak.xyz;
        float e=max(0.0,1.0-dot(q,q));
        sum+=e*e;
    }
    float T=exp(-min(100.0,sum*ds*cloudInvRadiiPeak.w*cloudMinExtinction.w));
    return float4(T*sceneSample.rgb+(1.0-T)*cloudSource.rgb,1);
}
)BH";

inline constexpr char kWeatherPerPixelGlsl[] = R"BH(#version 450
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
// Camera-relative AABB, ray origin is zero. Parallel rays are handled
// without multiplying an infinite reciprocal by zero.
bool clipFogAxis(float direction,float lo,float hi,inout float start,inout float end) {
    if(abs(direction)<1.0e-12) return lo<=0.0 && hi>=0.0;
    float a=lo/direction,b=hi/direction;
    start=max(start,min(a,b));
    end=min(end,max(a,b));
    return end>start;
}
// Integrate solar extinction through the same bounded density field.
// At each view sample, march toward the Sun until leaving the cloud AABB.
float cloudLobe(vec3 q,vec3 center,vec3 radius) {
    vec3 v=(q-center)/radius;
    float e=max(0.0,1.0-dot(v,v));
    return e*e;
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
float cloudDetailEnvelope(vec3 q,float base) {
    float detail=weather.cloudDetail.y;
    if(detail<=0.0||base<=0.0)return base;
    float broad=cloudGradientNoise(q,3.5);
    float fine=cloudGradientNoise(q,9.0);
    float erosion=0.22*detail*(0.7*(1.0-broad)+0.3*(1.0-fine));
    float shaped=clamp((sqrt(base)-erosion)/(1.0-erosion),0.0,1.0);
    float result=clamp(shaped*(0.65+0.35*broad+0.15*fine)*1.5,0.0,1.0);
    return base+(result-base)*detail;
}
float cloudCellularF1(vec3 q) {
    vec3 p=q*4.5+17.0;
    ivec3 cell=ivec3(floor(p));
    vec3 f=p-vec3(cell);
    float best=2.0;
    for(int i=0;i<27;++i) {
        ivec3 offset=ivec3(i%3-1,(i/3)%3-1,i/9-1);
        ivec3 c=cell+offset;
        uint h=uint(c.x)*73856093u ^ uint(c.y)*19349663u ^ uint(c.z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
        vec3 d=vec3(offset)+0.375+0.25*vec3(h&255u,(h>>8)&255u,(h>>16)&255u)/255.0-f;
        best=min(best,dot(d,d));
    }
    return sqrt(best);
}
float cloudCellularEnvelope(vec3 q,float base) {
    float strength=weather.cloudDetail.z;
    if(strength<=0.0||base<=0.0)return base;
    float puff=clamp(1.0-cloudCellularF1(q),0.0,1.0);
    float threshold=0.16+0.20*(1.0-puff);
    float shaped=clamp((sqrt(base)-threshold)/(1.0-threshold),0.0,1.0);
    float dense=clamp(shaped*(0.65+1.1*puff),0.0,1.0);
    return base+(dense-base)*strength;
}
float cloudLightTransport(float phase,float solar) {
    float w=weather.cloudDetail.w;
    if(w<=0.0)return phase*solar;
    return (1.0-w)*phase*solar+w*pow(solar,0.35);
}
float cloudCachedEnvelope(vec3 q) {
    if(any(greaterThanEqual(abs(q),vec3(1.0))))return 0.0;
    vec3 p=(q*0.5+0.5)*191.0;
    int z0=int(floor(p.z)),z1=min(z0+1,191);
    vec2 uv0=(vec2(z0%12,z0/12)*192.0+p.xy+0.5)/vec2(2304,3072);
    vec2 uv1=(vec2(z1%12,z1/12)*192.0+p.xy+0.5)/vec2(2304,3072);
    vec2 rg=mix(textureLod(cloudDensityAtlas,uv0,0.0).rg,
                textureLod(cloudDensityAtlas,uv1,0.0).rg,fract(p.z));
    return dot(rg,vec2(256.0,1.0))/257.0;
}
bool cloudEmptyFour(vec3 ray,float start,float ds,int i) {
    if(weather.fogSunDirection.w<1.5||weather.cloudCenterActive.w<2.5)return false;
    vec3 q0=(ray*(start+(float(i)+0.5)*ds)-weather.cloudCenterActive.xyz)*weather.cloudInvRadiiPeak.xyz;
    vec3 q1=(ray*(start+(float(i)+3.5)*ds)-weather.cloudCenterActive.xyz)*weather.cloudInvRadiiPeak.xyz;
    if(any(greaterThanEqual(abs(q0),vec3(1.0)))||any(greaterThanEqual(abs(q1),vec3(1.0))))return false;
    ivec3 a=ivec3(floor((q0*0.5+0.5)*191.0/16.0));
    ivec3 b=ivec3(floor((q1*0.5+0.5)*191.0/16.0));
    if(any(notEqual(a,b)))return false;
    ivec3 node=a*16;
    ivec2 pixel=ivec2((node.z%12)*192+node.x,(node.z/12)*192+node.y);
    return texelFetch(cloudDensityAtlas,pixel,0).b==0.0;
}
float cloudEnvelope(vec3 q) {
    if(weather.cloudCenterActive.w>2.5)return cloudCachedEnvelope(q);
    float e=max(0.0,1.0-dot(q,q));
    float base=e*e;
    float baseMask=1.0;
    if(weather.cloudMax.w>0.5 && weather.cloudDetail.x>0.0) {
        float emptyC=1.0-cloudLobe(q,vec3(0,-.33,0),vec3(.87,.48,.78));
        emptyC*=1.0-cloudLobe(q,vec3(-.49,-.14,.06),vec3(.46,.49,.56));
        emptyC*=1.0-cloudLobe(q,vec3(.48,-.18,-.04),vec3(.49,.50,.58));
        emptyC*=1.0-cloudLobe(q,vec3(-.25,.29,.08),vec3(.56,.65,.53));
        emptyC*=1.0-cloudLobe(q,vec3(.35,.12,-.15),vec3(.48,.58,.53));
        emptyC*=1.0-cloudLobe(q,vec3(-.10,.57,-.08),vec3(.38,.40,.40));
        emptyC*=1.0-cloudLobe(q,vec3(.11,-.02,.44),vec3(.49,.51,.51));
        float u=clamp((q.y+0.67)/0.14,0.0,1.0);
        baseMask=1.0-weather.cloudDetail.x+weather.cloudDetail.x*u*u*(3.0-2.0*u);
        base=base+(1.0-emptyC-base)*weather.cloudDetail.x;
    } else if(weather.cloudDetail.x<=0.0){
        // Smooth provider: retain base.
    } else {
    float empty=1.0-cloudLobe(q,vec3(0,-.12,0),vec3(.69,.63,.72));
    empty*=1.0-cloudLobe(q,vec3(-.46,.03,.10),vec3(.53,.49,.58));
    empty*=1.0-cloudLobe(q,vec3(.45,-.08,-.12),vec3(.54,.55,.59));
    empty*=1.0-cloudLobe(q,vec3(-.08,.43,-.16),vec3(.47,.56,.49));
    empty*=1.0-cloudLobe(q,vec3(.14,-.25,.46),vec3(.48,.48,.53));
    empty*=1.0-cloudLobe(q,vec3(.25,.28,-.42),vec3(.42,.46,.57));
        base=base+(1.0-empty-base)*weather.cloudDetail.x;
    }
    return baseMask*cloudCellularEnvelope(q,cloudDetailEnvelope(q,base));
}
float cloudSolarT(vec3 samplePos) {
    if(all(equal(weather.cloudSun.rgb,vec3(0.0)))||weather.cloudSunDirectionAlbedo.w==0.0)return 1.0;
    vec3 sun=weather.cloudSunDirectionAlbedo.xyz;
    float start=0.0,end=100000.0;
    vec3 lo=weather.cloudMinExtinction.xyz-samplePos,hi=weather.cloudMax.xyz-samplePos;
    if(!clipFogAxis(sun.x,lo.x,hi.x,start,end))return 1.0;
    if(!clipFogAxis(sun.y,lo.y,hi.y,start,end))return 1.0;
    if(!clipFogAxis(sun.z,lo.z,hi.z,start,end))return 1.0;
    int samples=(weather.cloudCenterActive.w==2.0||weather.cloudCenterActive.w==4.0)?12:24;
    float ds=(end-start)/float(samples),sum=0.0;
    for(int j=0;j<samples;++j) {
        vec3 q=(samplePos+sun*(start+(float(j)+0.5)*ds)-weather.cloudCenterActive.xyz)*
            weather.cloudInvRadiiPeak.xyz;
        sum+=cloudEnvelope(q);
    }
    return exp(-min(100.0,sum*ds*weather.cloudInvRadiiPeak.w*weather.cloudMinExtinction.w));
}
// Joint slice: a single unbounded height fog layer and one cloud.
// Exact fog optical depth for each interval; cloud density sampled at
// midpoint. Source weighting is by extinction, not alpha overlay order.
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
float cloudResidualLimit(vec3 hdr,float phase,bool joint) {
    if(mod(weather.fogSunDirection.w,2.0)<0.5)return 0.0;
    vec3 source=weather.cloudSource.rgb;
    if(weather.cloudSource.w>0.5)
        source=weather.cloudSunDirectionAlbedo.w*(source+weather.cloudSun.rgb*max(phase,1.0));
    vec3 bound=max(abs(hdr),source);
    if(joint)bound=max(bound,weather.fogSource.rgb);
    return 0.00025/max(1.0,max(bound.x,max(bound.y,bound.z)));
}
vec3 jointWeather(vec3 ray,float path,vec3 hdr) {
    float start=0.0,end=path;
    bool hit=!any(greaterThan(weather.cloudMinExtinction.xyz,weather.cloudMax.xyz));
    if(hit)hit=clipFogAxis(ray.x,weather.cloudMinExtinction.x,weather.cloudMax.x,start,end);
    if(hit)hit=clipFogAxis(ray.y,weather.cloudMinExtinction.y,weather.cloudMax.y,start,end);
    if(hit)hit=clipFogAxis(ray.z,weather.cloudMinExtinction.z,weather.cloudMax.z,start,end);
    float T=1.0;
    vec3 scatter=vec3(0.0,0.0,0.0);
    if(!hit) {
        jointSegment(jointFogTau(ray,0.0,path),0.0,vec3(0.0,0.0,0.0),T,scatter);
        return T*hdr+scatter;
    }
    jointSegment(jointFogTau(ray,0.0,start),0.0,vec3(0.0,0.0,0.0),T,scatter);
    float ds=(end-start)/64.0;
    float g=weather.cloudSun.w;
    float mu=clamp(dot(ray,weather.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu;
    float phase=(1.0-g*g)/(den*sqrt(den));
    float residualLimit=cloudResidualLimit(hdr,phase,true);
    for(int i=0;i<64;++i) {
        if(residualLimit>0.0 && T<=residualLimit)return scatter;
        if((i%4)==0 && cloudEmptyFour(ray,start,ds,i)){
            jointSegment(jointFogTau(ray,start+float(i)*ds,start+float(i+4)*ds),0.0,vec3(0.0),T,scatter);
            i+=3;continue;
        }
        float a=start+float(i)*ds,b=start+float(i+1)*ds;
        vec3 samplePos=ray*((a+b)*0.5);
        vec3 q=(samplePos-weather.cloudCenterActive.xyz)*weather.cloudInvRadiiPeak.xyz;
        float tc=max(0.0,cloudEnvelope(q))*weather.cloudInvRadiiPeak.w*weather.cloudMinExtinction.w*ds;
        vec3 light=weather.cloudSource.rgb;
        if(tc>0.0 && weather.cloudSource.w>0.5)
            light=weather.cloudSunDirectionAlbedo.w*(light+weather.cloudSun.rgb*cloudLightTransport(phase,cloudSolarT(samplePos)));
        jointSegment(jointFogTau(ray,a,b),tc,light,T,scatter);
    }
    jointSegment(jointFogTau(ray,end,path),0.0,vec3(0.0,0.0,0.0),T,scatter);
    return T*hdr+scatter;
}
// VQ015: stable shell geometry using CPU camera altitude, not subtraction
// of two large squared radii. The original local cloud ABI is unchanged.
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
// VQ022: share the six axis hash products across all eight lattice
// corners. Keep exact integer wraparound, corner IDs and accumulation order.
float planetaryCornerHashNoise(vec3 q,float scale){
    vec3 p=q*scale+17.0;
    ivec3 cell=ivec3(floor(p));
    vec3 f=p-vec3(cell);
    vec3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    uint x0=uint(cell.x)*73856093u,x1=x0+73856093u;
    uint y0=uint(cell.y)*19349663u,y1=y0+19349663u;
    uint z0=uint(cell.z)*83492791u,z1=z0+83492791u;
    uvec4 xy=uvec4(x0^y0,x1^y0,x0^y1,x1^y1);
    uvec4 lo=xy^z0,hi=xy^z1;
    lo^=lo>>16;lo*=0x7feb352du;lo^=lo>>15;
    hi^=hi>>16;hi*=0x7feb352du;hi^=hi>>15;
    float sum=0.0;
    for(int corner=0;corner<8;++corner){
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        uint g=(z==0?lo[corner&3]:hi[corner&3])&15u;
        vec3 d=f-vec3(x,y,z);
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float value=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=value*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
float planetaryNoise(vec3 q,float scale){
    if(weather.cloudDetail.z>=3.5)return planetaryCornerHashNoise(q,scale);
    return cloudGradientNoise(q,scale);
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
    float mask;
    if(mod(weather.cloudDetail.z,2.0)>0.5){
        // Bound the contribution of the uncomputed octave; no approximation.
        mask=1.0;
        if(coverage<1.0){
            float lower=0.7*planetaryNoise(weatherPos,1.0);
            float edge=1.0-coverage,width=max(0.05,coverage*0.3);
            if(lower+0.3<edge-0.00001)return 0.0;
            if(lower<edge+width+0.00001){
                float pattern=lower+0.3*planetaryNoise(weatherPos,3.0);
                mask=smoothstep(0.0,1.0,(pattern-edge)/width);
                if(mask==0.0)return 0.0;
            }
        }
    }else{
        float pattern=0.7*planetaryNoise(weatherPos,1.0)+0.3*planetaryNoise(weatherPos,3.0);
        mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    }
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return weather.cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*planetaryNoise(detailPos,8.0));
}
// VQ020: exact lattice gradient IDs, packed into 32 bits. A ray can
// cross many density samples inside one lattice cell; only hash on a miss.
struct PlanetaryLatticeCache {
    ivec3 cell;
    uint ids;
    bool valid;
};
PlanetaryLatticeCache planetaryEmptyLattice(){
    PlanetaryLatticeCache c;
    c.cell=ivec3(0,0,0);c.ids=0u;c.valid=false;return c;
}
float planetaryCachedNoise(vec3 q,float scale,inout PlanetaryLatticeCache cache){
    vec3 p=q*scale+17.0;
    ivec3 cell=ivec3(floor(p));
    vec3 f=p-vec3(cell);
    vec3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    if(!cache.valid||any(notEqual(cache.cell,cell))){
        uint ids=0u;
        for(int corner=0;corner<8;++corner){
            int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
            uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
            h^=h>>16;h*=0x7feb352du;h^=h>>15;
            ids|=(h&15u)<<uint(corner*4);
        }
        cache.cell=cell;cache.ids=ids;cache.valid=true;
    }
    float sum=0.0;
    for(int corner=0;corner<8;++corner){
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        vec3 d=f-vec3(x,y,z);
        uint g=(cache.ids>>uint(corner*4))&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float value=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=value*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
float planetaryDensityCached(vec3 pos,float sampleAlt,inout PlanetaryLatticeCache c1,inout PlanetaryLatticeCache c3,inout PlanetaryLatticeCache c8){
    if(mod(weather.cloudDetail.z,4.0)<1.5||weather.cloudDetail.z>=3.5)return planetaryDensityAt(pos,sampleAlt);
    float R=weather.cloudInvRadiiPeak.x;
    float radial=length(pos);
    float h=(sampleAlt-weather.cloudInvRadiiPeak.y)/(weather.cloudInvRadiiPeak.z-weather.cloudInvRadiiPeak.y);
    float coverage=weather.cloudMax.w;
    if(h<=0.0||h>=1.0||coverage<=0.0)return 0.0;
    vec3 offset=weather.cloudMinExtinction.xyz;
    float scale=weather.cloudDetail.x;
    vec3 weatherPos=(pos*(R/radial)-offset)/scale;
    vec3 detailPos=(pos-offset)/scale;
    float pattern=0.7*planetaryCachedNoise(weatherPos,1.0,c1)+0.3*planetaryCachedNoise(weatherPos,3.0,c3);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return weather.cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*planetaryCachedNoise(detailPos,8.0,c8));
}
float planetarySolarTau(vec3 pos,float alt,vec3 sun,float a,float b) {
    if(b<=a)return 0.0;
    int samples=weather.cloudMax.y>0.5?4:12;
    float ds=(b-a)/float(samples),sum=0.0;
    PlanetaryLatticeCache c1=planetaryEmptyLattice(),c3=planetaryEmptyLattice(),c8=planetaryEmptyLattice();
    for(int j=0;j<samples;++j){
        float t=a+(float(j)+0.5)*ds;
        sum+=planetaryDensityCached(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t),c1,c3,c8);
    }
    return sum*ds*weather.cloudMinExtinction.w;
}
// Antiderivative of the exact piecewise vertical envelope: smooth base,
// flat middle, smooth top. Integral over the entire layer is 0.76.
float planetaryVerticalPrimitive(float h) {
    h=clamp(h,0.0,1.0);
    if(h<0.18){float u=h/0.18;return 0.18*u*u*u*(1.0-0.5*u);}
    if(h<=0.70)return h-0.09;
    float u=(1.0-h)/0.30;
    return 0.76-0.30*u*u*u*(1.0-0.5*u);
}
float planetaryWeightedSolarT(vec3 pos,float alt,vec3 sun,float end,float mu) {
    float thickness=weather.cloudInvRadiiPeak.z-weather.cloudInvRadiiPeak.y;
    float h0=clamp((alt-weather.cloudInvRadiiPeak.y)/thickness,0.0,1.0);
    // Evaluate horizontal structure at the interval midpoint, then integrate
    // the vertical envelope analytically rather than sampling its ramps.
    float t=0.5*end;
    float h=clamp((planetaryAltitudeAt(pos,alt,sun,t)-weather.cloudInvRadiiPeak.y)/thickness,0.0,1.0);
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    float factor=planetaryDensityAt(pos+sun*t,weather.cloudInvRadiiPeak.y+h*thickness)/max(vertical,1.0e-6);
    float tau=factor*thickness/mu*(0.76-planetaryVerticalPrimitive(h0))*weather.cloudMinExtinction.w;
    return exp(-min(tau,100.0));
}
float planetarySolarT(vec3 pos,float alt) {
    vec3 sun=weather.cloudSunDirectionAlbedo.xyz;
    float lo,hi;
    // An outward ray cannot intersect smaller concentric spheres.
    bool outward=mod(weather.cloudDetail.z,2.0)>0.5&&dot(pos,sun)>0.001*length(pos);
    if(!outward&&planetaryRootsAt(pos,alt,sun,0.0,lo,hi)&&lo>=0.0&&hi>0.0)return 0.0;
    if(!planetaryRootsAt(pos,alt,sun,weather.cloudInvRadiiPeak.z,lo,hi))return 1.0;
    float a=max(0.0,lo),b=hi,innerLo,innerHi,tau=0.0;
    // Only outward, short horizontal excursions: near-horizon and
    // ground-intersecting rays always retain the full shell quadrature.
    float mu=dot(pos,sun)/length(pos);
    if(weather.cloudMax.y>0.5&&weather.cloudMax.z>0.5&&mu>=0.5&&a==0.0&&b>0.0&&
       b*sqrt(max(0.0,1.0-mu*mu))<=0.4*weather.cloudDetail.x)
        return planetaryWeightedSolarT(pos,alt,sun,b,mu);
    if(!outward&&planetaryRootsAt(pos,alt,sun,weather.cloudInvRadiiPeak.y,innerLo,innerHi)){
        tau+=planetarySolarTau(pos,alt,sun,a,min(b,innerLo));
        tau+=planetarySolarTau(pos,alt,sun,max(a,innerHi),b);
    }else tau=planetarySolarTau(pos,alt,sun,a,b);
    return exp(-min(tau,100.0));
}
bool planetaryInterval(vec3 ray,float a,float b,float residualLimit,inout float T,inout vec3 scatter) {
    if(b<=a)return false;
    bool fast=weather.cloudMax.y>0.5;
    // Short rays need fewer samples; reserve more for long grazing paths.
    int samples=fast?int(clamp(ceil((b-a)/max(100.0,weather.cloudDetail.x/8.0)),24.0,48.0)):64;
    float ds=(b-a)/float(samples);
    float g=weather.cloudSun.w,mu=clamp(dot(ray,weather.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    float cachedSolar=1.0;
    int lastSolar=-4;
    PlanetaryLatticeCache c1=planetaryEmptyLattice(),c3=planetaryEmptyLattice(),c8=planetaryEmptyLattice();
    for(int i=0;i<samples;++i){
        if(fast&&T<=residualLimit)return true;
        float left=a+float(i)*ds,right=a+float(i+1)*ds;
        float t=(left+right)*0.5;
        vec3 pos=weather.cloudCenterActive.xyz+ray*t;
        float alt=planetaryAltitudeAt(weather.cloudCenterActive.xyz,weather.cloudMax.x,ray,t);
        float tc=planetaryDensityCached(pos,alt,c1,c3,c8)*weather.cloudMinExtinction.w*ds;
        vec3 source=weather.cloudSource.rgb;
        if(tc>0.0&&weather.cloudSource.w>0.5){
            // Reuse sunlight across adjacent samples only while spatially close.
            // Long grazing rays refresh every sample instead of smearing shadows.
            int stride=fast&&ds<=weather.cloudDetail.x/16.0?2:1;
            if(!fast||i-lastSolar>=stride){
                if(mod(weather.cloudDetail.z,2.0)>0.5&&max(weather.cloudSun.x,max(weather.cloudSun.y,weather.cloudSun.z))==0.0)
                    cachedSolar=1.0;
                else cachedSolar=planetarySolarT(pos,alt);
                lastSolar=i;
            }
            source=weather.cloudSunDirectionAlbedo.w*(source+weather.cloudSun.rgb*cloudLightTransport(phase,cachedSolar));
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
bool planetaryReconstruct(vec2 uv,ivec2 dims,out vec4 transport){
    vec2 coord=uv*vec2(dims)-0.5;
    ivec2 base=ivec2(floor(coord));
    vec2 f=fract(coord);
    transport=vec4(0.0,0.0,0.0,0.0);
    for(int j=0;j<4;++j){
        int x=j&1,y=(j>>1)&1;
        ivec2 pixel=clamp(base+ivec2(x,y),ivec2(0,0),dims-1);
        vec4 value=texelFetch(cloudDensityAtlas,pixel,0);
        // An opaque representative cannot supply sky transport. Fall back
        // to exact full-resolution integration at silhouette boundaries.
        if(value.a<0.0)return false;
        float weight=(x!=0?f.x:1.0-f.x)*(y!=0?f.y:1.0-f.y);
        transport+=weight*value;
    }
    return true;
}
void main() {
    ivec2 dimensions=textureSize(sceneHdr,0);
    ivec2 transportDims=textureSize(cloudDensityAtlas,0);
    bool split=weather.cloudCenterActive.w==5.0&&weather.cloudDetail.y>1.5;
    bool reconstruct=split&&any(notEqual(transportDims,dimensions));
    bool transportOnly=split&&!reconstruct;
    ivec2 rasterDims=transportOnly?(dimensions+1)/2:dimensions;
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
    if(weather.cloudCenterActive.w==5.0){
        if(transportOnly&&!sky){outColor=vec4(0,0,0,-1);return;}
        vec4 transport;
        if(!(reconstruct&&sky&&planetaryReconstruct(uv,transportDims,transport)))
            transport=planetaryWeather(ray,path,transportOnly?vec3(65504.0):sceneSample.rgb);
        outColor=transportOnly?transport:vec4(transport.rgb+transport.a*sceneSample.rgb,1);
        return;
    }
    if(weather.cloudCenterActive.w>0.5 && weather.fogHeight.w>0.5) {
        outColor=vec4(jointWeather(ray,path,sceneSample.rgb),1);return;
    }
    if(weather.cloudCenterActive.w>0.5) {
        float start=0.0,end=path;
        outColor=vec4(sceneSample.rgb,1);
        if(any(greaterThan(weather.cloudMinExtinction.xyz,weather.cloudMax.xyz)))return;
        if(!clipFogAxis(ray.x,weather.cloudMinExtinction.x,weather.cloudMax.x,start,end))return;
        if(!clipFogAxis(ray.y,weather.cloudMinExtinction.y,weather.cloudMax.y,start,end))return;
        if(!clipFogAxis(ray.z,weather.cloudMinExtinction.z,weather.cloudMax.z,start,end))return;
        float ds=(end-start)/64.0;
        if(weather.cloudSource.w>0.5) {
            float T=1.0;
            vec3 scatter=vec3(0.0);
            float g=weather.cloudSun.w;
            float mu=clamp(dot(ray,weather.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
            float den=1.0+g*g-2.0*g*mu;
            float phase=(1.0-g*g)/(den*sqrt(den));
            float residualLimit=cloudResidualLimit(sceneSample.rgb,phase,false);
            for(int i=0;i<64;++i) {
                if(residualLimit>0.0 && T<=residualLimit){outColor=vec4(scatter,1);return;}
                if((i%4)==0 && cloudEmptyFour(ray,start,ds,i)){i+=3;continue;}
                vec3 samplePos=ray*(start+(float(i)+0.5)*ds);
                vec3 q=(samplePos-weather.cloudCenterActive.xyz)*weather.cloudInvRadiiPeak.xyz;
                float rho=cloudEnvelope(q);
                if(rho<=0.0)continue;
                float tau=rho*weather.cloudInvRadiiPeak.w*weather.cloudMinExtinction.w*ds;
                float stepT=exp(-min(tau,100.0));
                float weight=T*(tau<0.001?tau*(1.0-0.5*tau):1.0-stepT);
                float solar=cloudSolarT(samplePos);
                vec3 source=weather.cloudSunDirectionAlbedo.w*
                    (weather.cloudSource.rgb+weather.cloudSun.rgb*cloudLightTransport(phase,solar));
                scatter+=weight*source;
                T*=stepT;
            }
            outColor=vec4(T*sceneSample.rgb+scatter,1);
            return;
        }
        float sum=0.0;
        for(int i=0;i<64;++i) {
            if((i%4)==0 && cloudEmptyFour(ray,start,ds,i)){i+=3;continue;}
            vec3 q=(ray*(start+(float(i)+0.5)*ds)-weather.cloudCenterActive.xyz)*
                weather.cloudInvRadiiPeak.xyz;
            sum+=cloudEnvelope(q);
        }
        float T=exp(-min(100.0,sum*ds*weather.cloudInvRadiiPeak.w*weather.cloudMinExtinction.w));
        outColor=vec4(T*sceneSample.rgb+(1.0-T)*weather.cloudSource.rgb,1);
        return;
    }
    float segment=max(path-weather.fogDistance.w,0.0);
    float integral=heightIntegral(weather.fogHeight.y+ray.y*weather.fogDistance.w,
                                  ray.y,weather.fogHeight.x,segment);
    float tau=max(weather.fogDistance.x,0.0)*integral;
    if(weather.fogHeight.z>0.5) {
        tau=0.0;
        for(int i=0;i<min(32,int(weather.fogHeight.w));++i) {
            vec4 optical=weather.fogLayers[3*i];
            vec4 lo=weather.fogLayers[3*i+1],hi=weather.fogLayers[3*i+2];
            float start=optical.z,end=min(path,optical.w);
            if(end<=start || optical.x<=0.0) continue;
            if(hi.w>0.5) {
                if(!clipFogAxis(ray.x,lo.x,hi.x,start,end))continue;
                if(!clipFogAxis(ray.y,lo.y,hi.y,start,end))continue;
                if(!clipFogAxis(ray.z,lo.z,hi.z,start,end))continue;
            }
            tau+=optical.x*heightIntegral(lo.w+ray.y*start,ray.y,optical.y,end-start);
            if(tau>=100.0)break;
        }
    }
    float T=exp(-min(100.0,tau));
    vec3 hdr=sceneSample.rgb;
    float g=weather.fogSun.w;
    float mu=clamp(dot(ray,weather.fogSunDirection.xyz),-1.0,1.0);
    float denom=max(1.0+g*g-2.0*g*mu,0.0001);
    float phase=(1.0-g*g)/(denom*sqrt(denom));
    vec3 source=weather.fogSource.rgb+weather.fogSun.rgb*phase;
    outColor=vec4(T*hdr+(1.0-T)*source,1.0);
}
)BH";
} // namespace black::horizon::shaders
