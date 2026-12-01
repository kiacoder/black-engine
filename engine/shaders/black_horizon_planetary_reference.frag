#version 450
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
float cloudGradientNoise(vec3 q,float scale) {
    vec3 p=q*scale+17.0;
    ivec3 cell=ivec3(floor(p));
    vec3 f=p-vec3(cell);
    vec3 u=f*f*f*(f*(f*6.0-15.0)+10.0);
    int octave=scale==1.0?0:scale==3.0?1:2;
    ivec3 local=cell-ivec3(weather.fogLayers[93+octave].xyz);
    bool hit=weather.fogLayers[95].w==1.0&&!(any(lessThan(local,ivec3(0)))||any(greaterThanEqual(local,ivec3(32))));
    uint ids=0u;
    if(hit){
        int tx=(local.z%8)*32+local.x,ty=octave*128+(local.z/8)*32+local.y;
        uvec4 bytes=uvec4(texelFetch(cloudDensityAtlas,ivec2(tx,ty),0)*255.0+0.5);
        ids=bytes.x|(bytes.y<<8)|(bytes.z<<16)|(bytes.w<<24);
    }
    float sum=0.0;
    for(int z=0;z<2;++z)
    for(int y=0;y<2;++y)
    for(int x=0;x<2;++x) {
        uint g;
        if(hit)g=(ids>>(4*(x+2*y+4*z)))&15u;
        else{
        uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;
            g=h&15u;
        }
        vec3 d=f-vec3(x,y,z);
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
float planetaryDensityRadial(vec3 pos,float sampleAlt,float radial) {
    float R=weather.cloudInvRadiiPeak.x;
    float h=(sampleAlt-weather.cloudInvRadiiPeak.y)/(weather.cloudInvRadiiPeak.z-weather.cloudInvRadiiPeak.y);
    float coverage=weather.cloudMax.w;
    if(h<=0.0||h>=1.0||coverage<=0.0)return 0.0;
    vec3 offset=weather.cloudMinExtinction.xyz;
    float scale=weather.cloudDetail.x;
    vec3 weatherPos=(pos*(R/radial)-offset)/scale;
    vec3 detailPos=(pos-offset)/scale;
    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
    if(weather.cloudDetail.y==1.0&&mask==0.0)return 0.0;
    float vertical=smoothstep(0.0,1.0,h/0.18)*smoothstep(0.0,1.0,(1.0-h)/0.30);
    return weather.cloudInvRadiiPeak.w*vertical*mask*(0.65+0.35*cloudGradientNoise(detailPos,8.0));
}
float planetaryDensityAt(vec3 pos,float sampleAlt) {return planetaryDensityRadial(pos,sampleAlt,length(pos));}
float planetarySolarTau(vec3 pos,float alt,vec3 sun,float a,float b) {
    if(b<=a)return 0.0;
    const int samples=12;
    float ds=(b-a)/float(samples),sum=0.0;
    bool reuse=weather.fogLayers[92].w==1.0;
    float twiceDot=2.0*dot(pos,sun);
    for(int j=0;j<samples;++j){
        float t=a+(float(j)+0.5)*ds;
        if(reuse){
            vec3 samplePos=pos+sun*t;
            float radial=length(samplePos);
            float sampleAlt=alt+t*(twiceDot+t)/max(1.0,radial+weather.cloudInvRadiiPeak.x+alt);
            sum+=planetaryDensityRadial(samplePos,sampleAlt,radial);
        }else sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));
    }
    return sum*ds*weather.cloudMinExtinction.w;
}
float planetarySolarT(vec3 pos,float alt) {
    vec3 sun=weather.cloudSunDirectionAlbedo.xyz;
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
bool planetaryInterval(vec3 ray,float a,float b,float residualLimit,inout float T,inout vec3 scatter) {
    if(b<=a)return false;
    const int samples=64;
    float ds=(b-a)/float(samples);
    float g=weather.cloudSun.w,mu=clamp(dot(ray,weather.cloudSunDirectionAlbedo.xyz),-1.0,1.0);
    float den=1.0+g*g-2.0*g*mu,phase=(1.0-g*g)/(den*sqrt(den));
    for(int i=0;i<samples;++i){
        if(weather.cloudDetail.y==1.0&&T==0.0)return true;
        float left=a+float(i)*ds,right=a+float(i+1)*ds;
        float t=(left+right)*0.5;
        vec3 pos=weather.cloudCenterActive.xyz+ray*t;
        float alt=planetaryAltitudeAt(weather.cloudCenterActive.xyz,weather.cloudMax.x,ray,t);
        float tc=planetaryDensityAt(pos,alt)*weather.cloudMinExtinction.w*ds;
        vec3 source=weather.cloudSource.rgb;
        if(tc>0.0&&weather.cloudSource.w>0.5){
            float cachedSolar=1.0;
            if(weather.cloudDetail.y!=1.0||any(notEqual(weather.cloudSun.rgb,vec3(0.0))))cachedSolar=planetarySolarT(pos,alt);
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
    vec4 transport=planetaryWeather(ray,path,sceneSample.rgb);
    outColor=vec4(transport.rgb+transport.a*sceneSample.rgb,1);
}
