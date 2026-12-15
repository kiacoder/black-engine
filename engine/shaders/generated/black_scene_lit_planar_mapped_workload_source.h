R"BH(#version 450
layout(early_fragment_tests) in;
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform Material {
    vec4 baseFactor;
    vec4 material; // metal,rough,normalScale,doubleSided
    vec4 alpha; // cutoff,mask,unused,unused
    vec4 emission;
} params;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(location=0) out vec4 result;
uint traceFullNodes=0u,traceCachedNodes=0u,traceTriangles=0u;
uint traceEmpty=0u,traceBounded=0u,traceFullCalls=0u,traceNarrow=0u,traceExhausted=0u,traceBlocked=0u,traceChart=0u;

layout(set=0,binding=7,std140) uniform CameraLights {
    vec4 eye;
    vec4 rightScale;
    vec4 upScale;
    vec4 forwardDir;
    vec4 projection; // A,B,1/width,1/height
    vec4 sunDirCount;
    vec4 sunColorLux;
    vec4 lights[32]; // position/radius, color/intensity
    vec4 planar; // plane X and receiver-side sign
    vec4 sky[6];
    vec4 giPolicy;
    vec4 areaPolicy;
} scene;
vec3 cameraRay(){
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    return scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
}
vec3 evalBrdf(vec3 base,float metal,vec3 n,float rough,vec3 v,vec3 l,vec3 incoming){
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0)return vec3(0);
    vec3 hv=l+v;
    if(dot(hv,hv)<1e-10)return vec3(0);
    vec3 h=normalize(hv);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=(1.0-nh*nh)+nh*nh*a2;
    float D=a2/(3.141592653589793*max(denom*denom,1e-14));
    float vis=0.5/max(nl*sqrt(nv*nv*(1.0-a2)+a2)+nv*sqrt(nl*nl*(1.0-a2)+a2),1e-7);
    vec3 f0=mix(vec3(0.04),base,metal);
    vec3 F=f0+(1.0-f0)*pow(1.0-vh,5.0);
    return ((1.0-F)*(1.0-metal)*base/3.141592653589793+D*vis*F)*incoming*nl;
}
layout(binding=10) uniform sampler2D sunDepth;
layout(binding=11) uniform sampler2D pointDepth;
layout(binding=8) uniform sampler2D emissionTex;
layout(std140,binding=14) uniform SunMap {vec4 unusedCamera[5];mat4 shadowMatrix;vec4 params;mat4 farMatrix;vec4 farParams;} shadow;
float reflectedSun(vec3 world,vec3 gn){
    mat4 matrix=shadow.shadowMatrix;vec4 policy=shadow.params;
    vec3 q=(matrix*vec4(world,1)).xyz;
    vec2 uv=vec2(q.x,-q.y)*.5+.5;
    ivec2 size=ivec2(textureSize(sunDepth,0).y);ivec2 pageOffset=ivec2(0);
    if(shadow.farParams.y>.5&&(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1)))||q.z<0||q.z>1)){
        matrix=shadow.farMatrix;policy=vec4(shadow.farParams.x,shadow.params.yz,shadow.farParams.w);
        q=(matrix*vec4(world,1)).xyz;uv=vec2(q.x,-q.y)*.5+.5;pageOffset.x=size.x;
    }
    if(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,vec2(1)))||q.z<0||q.z>1)return 1;
    vec2 t=uv*vec2(size)-.5;ivec2 origin=ivec2(floor(t))-1;
    vec2 f=fract(t);
    vec4 wx=vec4(1-f.x,2-f.x,1+f.x,f.x),wy=vec4(1-f.y,2-f.y,1+f.y,f.y);
    // Analytic receiver-plane slope in orthographic shadow coordinates.
    mat3 m=mat3(matrix);
    vec3 pn=transpose(inverse(m))*gn;
    vec2 grad=abs(pn.z)>1e-6?(-pn.xy/pn.z)*vec2(2,-2)/vec2(size):vec2(0);
    if(any(isnan(grad))||any(isinf(grad)))grad=vec2(0);
    float vis=0;
    for(int y=0;y<4;++y)for(int x=0;x<4;++x){
        ivec2 p=origin+ivec2(x,y);
        float stored=1;
        if(all(greaterThanEqual(p,ivec2(0)))&&all(lessThan(p,size)))stored=texelFetch(sunDepth,p+pageOffset,0).r;
        float correction=clamp(dot(grad,vec2(p)-t),-policy.w,policy.w);
        vis+=wx[x]*wy[y]*(q.z+correction-policy.x<=stored?1:0);
    }
    return vis/16;
}
layout(std430,binding=13) readonly buffer GiWorldField {uint giField[];};
#define F(x) uintBitsToFloat(x)
vec3 giLoad3(uint p){return vec3(F(giField[16u+p]),F(giField[16u+p+1u]),F(giField[16u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 inv,bvec3 parallel,float mn,float mx){
    if(any(bvec3(parallel.x&&(o.x<lo.x||o.x>hi.x),parallel.y&&(o.y<lo.y||o.y>hi.y),parallel.z&&(o.z<lo.z||o.z>hi.z))))return false;
    vec3 a=(lo-o)*inv,b=(hi-o)*inv;
    vec3 lower=mix(min(a,b),vec3(-3.402823e38),parallel),upper=mix(max(a,b),vec3(3.402823e38),parallel);
    float t0=max(mn,max(lower.x,max(lower.y,lower.z))),t1=min(mx,min(upper.x,min(upper.y,upper.z)));
    return t0<=t1;
}
bool giTriHit(uint p,vec3 o,vec3 d,float mn,float mx,out float t){
    vec3 a=giLoad3(p),e1=giLoad3(p+4u)-a,e2=giLoad3(p+8u)-a;
    vec3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    vec3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    vec3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}


// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(vec3 o,vec3 d,float distance,inout uint nt,inout uint tt){
    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);
    uint n=0u;
    while(n<giField[16u]){
        if(nt>=giField[6u])return 2u;
        ++nt;++traceFullNodes;
        uint a=4u+n*12u,c=giField[16u+a+7u],escape=giField[16u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;++traceTriangles;
            uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,uint narrowEntry,inout uint nt,inout uint tt){
    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=giField[entry],count=giField[entry+1u];
    if(count==0xffffffffu){++traceFullCalls;return giSegment(o,d,distance,nt,tt);}
    uint data=table+maskCount*16u+offset;
    if(narrowEntry!=0xffffffffu){
        uint narrowCount=giField[narrowEntry+1u];
        if(narrowCount!=0xffffffffu){++traceNarrow;
            count=narrowCount;
            uint base=giField[1u];
            data=base+4u+2u*giField[base+2u]+giField[narrowEntry];
        }
    }
    if(count==0u){++traceEmpty;return 0u;}
    ++traceBounded;
    for(uint i=0u;i<count;++i){
        if(nt>=giField[6u])return 2u;
        ++nt;++traceCachedNodes;
        uint a=4u+giField[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance))continue;
        uint c=giField[16u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;++traceTriangles;
            uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
float giSupportVisibility(vec3 o,vec3 probe,vec3 lo,vec3 hi,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    const float extent=.18;
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=giField[entry],count=giField[entry+1u];
    if(count==0u)return 1.0;
    uint data=table+maskCount*16u+offset;
    vec3 rays[8];
    uint alive=255u;
    for(uint k=0u;k<8u;++k){
        vec3 signv=vec3(float(k&1u),float((k>>1u)&1u),float((k>>2u)&1u))*2.0-1.0;
        rays[k]=clamp(probe+signv*extent,lo,hi)-o;
    }
    vec3 d=probe-o;
    bvec3 parallel=equal(d,vec3(0));
    vec3 inv=1.0/mix(d,vec3(1),parallel);
    bool fallback=count==0xffffffffu;
    uint limit=fallback?giField[16u]:count;
    uint i=0u;
    while(i<limit&&alive!=0u){
        if(nt>=giField[6u])return -1.0;
        ++nt;
        uint node=fallback?i:giField[data+i];
        uint a=4u+node*12u,c=giField[16u+a+7u],escape=giField[16u+a+8u];
        if(!giBoxHit(giLoad3(a)-vec3(extent+.001),giLoad3(a+4u)+vec3(extent+.001),o,inv,parallel,0.0,1.0)){
            i=fallback?escape:i+1u;continue;
        }
        if(c==0u){++i;continue;}
        for(uint j=0u;j<c&&alive!=0u;++j){
            uint tri=giField[18u]+(giField[16u+a+3u]+j)*12u;
            uint remaining=alive;
            while(remaining!=0u){
                uint k=uint(findLSB(remaining));remaining&=remaining-1u;
                if(tt>=giField[7u])return -1.0;
                ++tt;
                float t=0.0;
                if(giTriHit(tri,o,rays[k],0.0,1.0,t)&&t<1.0)alive&=~(1u<<k);
            }
        }
        i=fallback?escape:i+1u;
    }
    return float(bitCount(alive))*.125;
}

vec3 giWorldRead(uint p){return vec3(F(giField[p]),F(giField[p+1u]),F(giField[p+2u]));}
bool giSurfaceEnergy(vec3 world,vec3 gn,vec3 normal,out vec3 energy){
    uint start=giField[1u];
    uint magic=giField[start];if(magic!=0x42534732u&&magic!=0x42534733u)return false;
    vec3 n=abs(normal);
    uint axis=n.x>=n.y&&n.x>=n.z?0u:(n.y>=n.z?1u:2u);
    if(n[axis]<.98)return false;
    uint face=axis*2u+(normal[axis]<0.0?1u:0u),p=start+4u+10u*face;
    float plane=F(giField[p+4u]);
    vec2 uv=axis==0u?world.yz:axis==1u?world.xz:world.xy;
    vec2 lo=vec2(F(giField[p+5u]),F(giField[p+6u])),hi=vec2(F(giField[p+7u]),F(giField[p+8u]));
    bool matched=abs(world[axis]-plane)<=.004&&all(greaterThanEqual(uv,lo-vec2(.001)))&&all(lessThanEqual(uv,hi+vec2(.001)));
    if(!matched){
        if(magic!=0x42534733u)return false;
        // Extra charts sorted by face and exact world plane, with >=4mm
        // separation. Lower-bound search, no scan of unrelated surfaces.
        uint first=6u,last=giField[start+2u];
        float target=world[axis]-.0015;
        while(first<last){
            uint mid=first+(last-first)/2u,q=start+4u+10u*mid;
            uint f=giField[q];float y=F(giField[q+4u]);
            if(f<face||(f==face&&y<target))first=mid+1u;else last=mid;
        }
        if(first>=giField[start+2u])return false;
        p=start+4u+10u*first;
        if(giField[p]!=face||abs(F(giField[p+4u])-world[axis])>.0015)return false;
        lo=vec2(F(giField[p+5u]),F(giField[p+6u]));hi=vec2(F(giField[p+7u]),F(giField[p+8u]));
        if(any(lessThan(uv,lo-vec2(.001)))||any(greaterThan(uv,hi+vec2(.001))))return false;
    }
    uvec2 size=uvec2(giField[p+1u],giField[p+2u]);
    vec2 q=clamp((uv-lo)/(hi-lo),vec2(0),vec2(1))*vec2(size-uvec2(1));
    uvec2 a=uvec2(q),b=min(a+uvec2(1),size-uvec2(1));
    vec2 f=fract(q);
    uint data=start+giField[p+3u];
    vec3 e00=giWorldRead(data+4u*(a.y*size.x+a.x));
    vec3 e10=giWorldRead(data+4u*(a.y*size.x+b.x));
    vec3 e01=giWorldRead(data+4u*(b.y*size.x+a.x));
    vec3 e11=giWorldRead(data+4u*(b.y*size.x+b.x));
    energy=mix(mix(e00,e10,f.x),mix(e01,e11,f.x),f.y);
    return true;
}

vec3 giWorldBounce(vec3 world,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    vec3 chartEnergy=vec3(0);
    if(scene.giPolicy.w>2.5&&giSurfaceEnergy(world,geometricNormal,normal,chartEnergy)){traceChart=1u;return chartEnergy*base*((1.0-metal)/3.14159265358979323846);}

    vec3 origin=giWorldRead(8u),spacing=giWorldRead(12u);
    uint packed=giField[15u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bvec3 below=lessThan(u,vec3(0)),above=greaterThan(u,vec3(dims-uvec3(1)));
    bool edgeReceiver=any(below)||any(above);
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=giField[4u];
    uint fieldMagic=giField[0u];
    const uint compactLobes=1u;
    const uint fastUnknown=0u;
    uint cert=edgeReceiver?0u:giField[start+96u*giField[5u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(giField[11u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
    uint narrowBase=0xffffffffu;
    if(edgeReceiver&&giField.length()>giField[1u]+4u&&giField[giField[1u]+3u]==8800u){
        uint axis=3u,side=0u,n=0u;
        for(uint a=0u;a<3u;++a)if(below[a]||above[a]){axis=a;side=above[a]?1u:0u;++n;}
        if(n==1u){
            float edge=origin[axis]+float(side)*spacing[axis]*float(dims[axis]-1u);
            float outside=(rayOrigin[axis]-edge)*(side==1u?1.0:-1.0);
            if(outside>=.006&&outside<=.0088){
                uint a=(axis+1u)%3u,b=(axis+2u)%3u;
                uint face=axis==0u?0u:2u*subDims.y*subDims.z;
                if(axis==2u)face+=2u*subDims.z*subDims.x;
                face+=side*subDims[a]*subDims[b]+si[b]*subDims[a]+si[a];
                narrowBase=giField[1u]+4u+16u*face;
                uint base=giField[1u],maskStart=base+giField[base+1u];
                if(giField.length()==maskStart+giField[base+2u]/8u)
                    cert=giField[maskStart+face];
            }
        }
    }
    vec3 energy=vec3(0,0,0);
    float coverage=0.0,unresolvedWeight=0.0;
    uint nt=0u,tt=0u;
    // Continuous tensor-product weights remove artificial tetrahedral planes.
    // All eight corners share the same face interpolation across grid cells.
    for(uint k=0u;k<8u;++k){
        uvec3 corner=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float wx=(k&1u)!=0u?f.x:1.0-f.x;
        float wy=(k&2u)!=0u?f.y:1.0-f.y;
        float wz=(k&4u)!=0u?f.z:1.0-f.z;
        float w=wx*wy*wz;
        if(w<=0.0)continue;
        uint visibility=(cert>>(2u*k))&3u;
        if(scene.giPolicy.w>1.5&&scene.giPolicy.w<2.5){
            float v=giSupportVisibility(rayOrigin,origin+spacing*vec3(corner),origin,origin+spacing*vec3(dims-uvec3(1)),((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,nt,tt);
            if(v<0.0){unresolvedWeight+=w;continue;}
            w*=v;
            if(w<=0.0)continue;
        }else if(visibility==2u)continue;
        else if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,narrowBase==0xffffffffu?narrowBase:narrowBase+2u*k,nt,tt);
                if(state==2u){++traceExhausted;unresolvedWeight+=w;continue;}
                if(state==1u){++traceBlocked;continue;}
            }
        }
        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
        for(uint a=0u;a<3u;++a){
            float nw=normal[a]*normal[a];
            if(nw>1e-8){
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                vec3 lobe=giWorldRead(start+l);
                if(compactLobes==0u)lobe+=giWorldRead(start+l+4u);
                energy+=lobe*(w*nw);
            }
        }
        coverage+=w;
    }
    // Do not magnify a nearly invisible probe to full brightness.
    // Low supported weight fades smoothly to zero instead of jumping.
    return energy/max(coverage+unresolvedWeight,0.25)*base*((1.0-metal)/3.14159265358979323846);
}


vec3 outdoorSky(vec3 pos,vec3 n,vec3 base,float metal){
    // Diagnostic fixture: only the terrain beyond the east facade is
    // classified as outdoors. No unoccluded ambient added inside the room.
    float exterior=smoothstep(scene.giPolicy.y,scene.giPolicy.y+.2,pos.x);
    vec3 energy=vec3(0);
    for(int k=0;k<3;++k)energy+=n[k]*n[k]*scene.sky[k*2+(n[k]<0.0?1:0)].rgb;
    return exterior*energy*base*(1.0-metal);
}
float localVisibility(uint id,vec3 q,float radius,vec3 gn,uint sampleIndex){
    const float nearZ=.1,guard=1.015625;
    int tile=scene.areaPolicy.x>.5?130:260;
    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(id>=16u||z<nearZ||radius<=nearZ)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u),slot=id*6u+f;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 center=(0.5+vec2(p.x,-p.y)/(2.0*z*guard))*float(tile)-0.5;
    ivec2 origin=ivec2(floor(center)),base=ivec2(int(slot%12u),int(slot/12u))*260+ivec2(int(sampleIndex&1u),int(sampleIndex>>1u))*tile;
    float depth=radius/(radius-nearZ)*(1.0-nearZ/z);
    vec2 grad=vec2(0);
    float planeDistance=dot(gn,q);
    float slopeThreshold=1.e-3*max(length(q),1.e-4);
    if(abs(planeDistance)>0.0){
        vec2 pn;
        if(f==0u)pn=vec2(-gn.z,gn.y);else if(f==1u)pn=vec2(gn.z,gn.y);
        else if(f==2u)pn=vec2(gn.x,-gn.z);else if(f==3u)pn=vec2(gn.x,gn.z);
        else if(f==4u)pn=gn.xy;else pn=vec2(-gn.x,gn.y);
        grad=-radius/(radius-nearZ)*nearZ*2.0*guard*vec2(pn.x,-pn.y)/(sign(planeDistance)*max(abs(planeDistance),slopeThreshold)*float(tile));
    }
    vec2 t=fract(center);float visibility=0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0),ivec2(tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        float corrected=depth+clamp(dot(grad,vec2(tap)-center),-.002,.002)*smoothstep(0.0,slopeThreshold,abs(planeDistance));
        float bias=.00035;
        if(scene.areaPolicy.x>1.5&&scene.areaPolicy.x<3.5){
            float A=radius/(radius-nearZ);
            float tapZ=A*nearZ/max(A-corrected,1.e-6);
            float biasedZ=max(nearZ,tapZ-.005);
            bias=max(0.0,A*nearZ*(1.0/biasedZ-1.0/tapZ));
        }
        corrected-=bias;
        visibility+=w*(corrected<=texelFetch(pointDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 localLight(uint i,vec4 pr,vec4 ci,vec3 pos,vec3 base,float metal,vec3 n,float rough,vec3 v,vec3 gn,float falloff){
    vec3 sum=vec3(0);
    vec3 centerDelta=pr.xyz-pos+vec3(0,scene.areaPolicy.w,0);
    vec2 extent=scene.areaPolicy.yz*.57735026919;
    // Conservative support bound, not an approximation of the BRDF.
    if(ci.w<=0.0||centerDelta.y<=0.0||dot(n,centerDelta)+dot(abs(n.xz),extent)<-1.e-5)return sum;
    for(uint k=0u;k<4u;++k){
        vec3 offset=vec3((k&1u)!=0u?1.0:-1.0,0,(k&2u)!=0u?1.0:-1.0)*vec3(scene.areaPolicy.y,0,scene.areaPolicy.z)*.57735026919;
        offset.y=scene.areaPolicy.w;
        vec3 delta=(pr.xyz+offset)-pos;float d2=dot(delta,delta);
        if(d2<1e-8||delta.y<=0.0||dot(n,delta)<=0.0)continue;
        vec3 l=delta*inversesqrt(d2);
        vec3 incoming=ci.rgb*(.25*ci.w*falloff*falloff*l.y/max(d2,.01));
        float visibility=localVisibility(i,-delta,pr.w+.65,gn,k);
        if(visibility>0.0)sum+=evalBrdf(base,metal,n,rough,v,l,incoming)*visibility;
    }
    return sum;
}
vec3 shadePbr(vec3 base,float metal,vec3 n,float rough,vec3 ray,float distance,vec3 gn,float leaf){
    vec3 v=normalize(-ray);
    vec3 pos=scene.eye.xyz+ray*distance;
    vec3 incoming=scene.sunColorLux.rgb*scene.sunColorLux.w;
    vec3 sum=(evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,incoming)*(1.0-leaf)+base*(1.0-metal)*incoming*(leaf*max(dot(-n,scene.sunDirCount.xyz),0.0)/3.141592653589793))*reflectedSun(pos,gn);
    for(int i=0;i<int(scene.sunDirCount.w);++i){
        vec4 pr=scene.lights[i*2],ci=scene.lights[i*2+1];
        vec3 delta=pr.xyz-pos;
        float d2=dot(delta,delta);
        if(d2>=pr.w*pr.w||d2<1e-8)continue;
        float q=d2/(pr.w*pr.w);
        float falloff=max(1.0-q*q,0.0);
        if(scene.areaPolicy.x>.5){sum+=localLight(uint(i),pr,ci,pos,base,metal,n,rough,v,gn,falloff);continue;}
        if(dot(n,delta)<=0||ci.w<=0||(scene.giPolicy.z>0.0&&delta.y<=0.0))continue;
        sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff*(scene.giPolicy.z>0.0?max(delta.y*inversesqrt(d2),0.0):1.0)/max(d2+scene.giPolicy.z*scene.giPolicy.z,0.01)))*localVisibility(uint(i),-delta,pr.w,gn,0u);
    }
    return sum;
}
void main(){
    vec4 a=texture(albedoTexture,fragUv)*params.baseFactor;
    if(params.alpha.y>0.5 && a.a<params.alpha.x)discard;
    vec3 n=normalize(fragNormal);
    vec4 mr=texture(metallicRoughnessTexture,fragUv);
    float metal=clamp(mr.b*params.material.x,0.0,1.0);
    float rough=clamp(mr.g*params.material.y,0.045,1.0);
    vec3 t=fragTangent-n*dot(n,fragTangent);
    if(dot(t,t)>1e-10){
        t=normalize(t);
        vec3 b=normalize(cross(n,t))*fragTangentSign;
        vec3 q=texture(normalTexture,fragUv).rgb*2.0-1.0;
        q.xy*=params.material.z;
        if(dot(q,q)>1e-10)n=normalize(t*q.x+b*q.y+n*q.z);
    }
    if(params.material.w>0.5 && !gl_FrontFacing)n=-n;
    float distance=1.0/gl_FragCoord.w;
    vec3 world=scene.eye.xyz+cameraRay()*distance;
    if(scene.planar.y*(world.x-scene.planar.x)<.01)discard;
    vec3 gn=normalize(fragNormal);
    if(dot(gn,n)<0)gn=-gn;
    float leaf=scene.giPolicy.x>.5&&(params.alpha.z>1.5||(params.alpha.z>.5&&fragUv.x>=.375))?params.alpha.w:0.0;
    vec3 indirect=scene.giPolicy.x>.5?giWorldBounce(world,n,gn,a.rgb,metal)+mix(outdoorSky(world,n,a.rgb,metal),outdoorSky(world,-n,a.rgb,metal),leaf):vec3(0);
    uint flags=traceEmpty|(traceBounded<<4u)|(traceFullCalls<<8u)|(traceNarrow<<12u)|(traceExhausted<<16u)|(traceBlocked<<20u);
    result=vec4(float(traceFullNodes+(traceChart<<14u)+(1u<<15u)),float(traceCachedNodes),float(traceTriangles),float(flags));
}
)BH"
