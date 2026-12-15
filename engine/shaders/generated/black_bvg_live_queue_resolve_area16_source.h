R"BH(#version 450
layout(binding=0) uniform sampler2D albedoTex;
layout(binding=1) uniform sampler2D normalTex;
layout(binding=2) uniform sampler2D depthTex;
layout(binding=10) uniform sampler2D visibilityTex;
layout(binding=11) uniform sampler2D pointDepth;
layout(binding=12) uniform sampler2D emissionTex;
layout(binding=14) uniform sampler2D rasterPlaneTex;
layout(location=0) out vec4 result;
layout(std430,binding=15) readonly buffer QueueResult{uint queueResult[];};
layout(set=0,binding=7,std140) uniform CameraLights {
    vec4 eye;
    vec4 rightScale;
    vec4 upScale;
    vec4 forwardDir;
    vec4 projection; // A,B,1/width,1/height
    vec4 sunDirCount;
    vec4 sunColorLux;
    vec4 lights[32]; // position/radius, color/intensity
    vec4 planar;
    vec4 sky[6];
    vec4 giPolicy;
    vec4 areaPolicy;
} scene;
layout(std430,set=0,binding=8) readonly buffer LightRecords { vec4 records[]; };
layout(std430,set=0,binding=9) readonly buffer LightGrid { uint grid[]; };
bool locateEdge(uint base,uint n,float v,out uint cell){
    if(isnan(v)||isinf(v)||v<uintBitsToFloat(grid[base])||
       v>uintBitsToFloat(grid[base+n]))return false;
    uint lo=0u,hi=n;
    while(lo+1u<hi){
        uint mid=lo+(hi-lo)/2u;
        if(v<uintBitsToFloat(grid[base+mid]))hi=mid;else lo=mid;
    }
    cell=lo;return true;
}
bool selectAxes(float distance,uint count,out uvec3 cells){
    if(grid.length()<11||grid[1]!=count||count==0u||count>4096u)return false;
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    if(nx==0u||ny==0u||nz==0u||nx>262144u/ny||nx*ny>262144u/nz||
       words!=(count+31u)/32u)return false;
    uint base=11u+nx+ny+nz;
    if(grid[7]!=base||base+(nx+ny+nz)*words!=uint(grid.length()))return false;
    vec2 ndc=gl_FragCoord.xy*scene.projection.zw*2.0-1.0;
    uint x,y,z;
    if(!locateEdge(8u,nx,ndc.x*length(scene.rightScale.xyz),x)||
       !locateEdge(9u+nx,ny,ndc.y*length(scene.upScale.xyz),y)||
       !locateEdge(10u+nx+ny,nz,distance,z))return false;
    cells=uvec3(x,nx+y,nx+ny+z);return true;
}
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
float localVisibility(uint id,vec3 q,float radius,vec3 gn,uint sampleIndex){
    const float nearZ=.1,guard=1.015625;
    int tile=130;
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
    ivec2 origin=ivec2(floor(center)),base=ivec2(int(slot%12u),int(slot/12u))*520+ivec2(int(sampleIndex&3u),int(sampleIndex>>2u))*tile;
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
    vec2 extent=scene.areaPolicy.yz*.8611363116;
    // Conservative support bound, not an approximation of the BRDF.
    if(ci.w<=0.0||centerDelta.y<=0.0||dot(n,centerDelta)+dot(abs(n.xz),extent)<-1.e-5)return sum;
    const vec4 nodes=vec4(-.8611363116,-.3399810436,.3399810436,.8611363116);
    const vec4 weights=vec4(.1739274226,.3260725774,.3260725774,.1739274226);
    for(uint k=0u;k<16u;++k){
        vec3 offset=vec3(nodes[k&3u]*scene.areaPolicy.y,0,nodes[k>>2u]*scene.areaPolicy.z);
        offset.y=scene.areaPolicy.w;
        vec3 delta=(pr.xyz+offset)-pos;float d2=dot(delta,delta);
        if(d2<1e-8||delta.y<=0.0||dot(n,delta)<=0.0)continue;
        vec3 l=delta*inversesqrt(d2);
        vec3 incoming=ci.rgb*(weights[k&3u]*weights[k>>2u]*ci.w*falloff*falloff*l.y/max(d2,.01));
        float visibility=localVisibility(i,-delta,pr.w+.65,gn,k);
        if(visibility>0.0)sum+=evalBrdf(base,metal,n,rough,v,l,incoming)*visibility;
    }
    return sum;
}
vec3 shadePbr(vec3 base,float metal,vec3 n,float rough,vec3 ray,float distance,vec3 gn,float leaf){
    vec3 v=normalize(-ray);
    vec3 pos=scene.eye.xyz+ray*distance;
    vec3 incoming=scene.sunColorLux.rgb*scene.sunColorLux.w;
    float visibility=texelFetch(visibilityTex,ivec2(gl_FragCoord.xy),0).r;
    vec3 sum=(evalBrdf(base,metal,n,rough,v,scene.sunDirCount.xyz,incoming)*(1.0-leaf)+base*(1.0-metal)*incoming*(leaf*max(dot(-n,scene.sunDirCount.xyz),0.0)/3.141592653589793))*visibility;
    uint count=uint(records.length())/2u;
    uvec3 cells;
    bool indexed=selectAxes(distance,count,cells);
    uint words=(count+31u)/32u;
    for(uint w=0u;w<words;++w){
        uint mask=0xffffffffu;
        if(indexed){
            uint base=grid[7];
            mask=grid[base+cells.x*words+w]&grid[base+cells.y*words+w]&grid[base+cells.z*words+w];
        }
        if(w+1u==words&&count%32u!=0u)mask&=(1u<<(count%32u))-1u;
        while(mask!=0u){
            uint i=w*32u+uint(findLSB(mask));mask&=mask-1u;
        vec4 pr=records[i*2u],ci=records[i*2u+1u];
        vec3 delta=pr.xyz-pos;
        float d2=dot(delta,delta);
        if(d2>=pr.w*pr.w||d2<1e-8)continue;
        float q=d2/(pr.w*pr.w);
        float falloff=max(1.0-q*q,0.0);
        if(scene.areaPolicy.x>.5){sum+=localLight(i,pr,ci,pos,base,metal,n,rough,v,gn,falloff);continue;}
        if(dot(n,delta)<=0.0||ci.w<=0.0||(scene.giPolicy.z>0.0&&delta.y<=0.0))continue;
        sum+=evalBrdf(base,metal,n,rough,v,delta*inversesqrt(d2),ci.rgb*(ci.w*falloff*falloff*(scene.giPolicy.z>0.0?max(delta.y*inversesqrt(d2),0.0):1.0)/max(d2+scene.giPolicy.z*scene.giPolicy.z,0.01)))*localVisibility(i,-delta,pr.w,gn,0u);
        }
    }
    return sum;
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
        ++nt;
        uint a=4u+n*12u,c=giField[16u+a+7u],escape=giField[16u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;
            uint b=giField[18u]+(giField[16u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,uint narrowEntry,uint fineChild,inout uint nt,inout uint tt){
    bvec3 parallel=equal(d,vec3(0));vec3 inv=1.0/mix(d,vec3(1),parallel);
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=giField[entry],count=giField[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    if(narrowEntry!=0xffffffffu){
        uint narrowCount=giField[narrowEntry+1u];
        if(narrowCount!=0xffffffffu){
            count=narrowCount;
            uint base=giField[1u];
            data=base+4u+2u*giField[base+2u]+giField[narrowEntry];
        }
    }
    if(scene.giPolicy.x<1.5){
        uint base=giField[giField.length()-1u];
        uint id=giField[base+8u+cellRay];
        if(id!=0u){
            uint entry=base+8u+giField[base+2u]+16u*(id-1u)+2u*fineChild;
            count=giField[entry+1u];
            data=base+8u+giField[base+2u]+16u*giField[base+3u]+giField[entry];
        }
    }
    for(uint i=0u;i<count;++i){
        if(nt>=giField[6u])return 2u;
        ++nt;
        uint a=4u+giField[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,inv,parallel,0.0,distance))continue;
        uint c=giField[16u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=giField[7u])return 2u;
            ++tt;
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

uvec2 giOrientedCandidates(vec3 world,out uint b){
    uint start=giField[1u];
    if(giField[start]!=0x42534733u)return uvec2(0);
    b=start+giField[start+1u];
    if(b+16u>giField.length()||giField[b]!=0x424f4731u)return uvec2(0);
    if(any(lessThan(world,giWorldRead(b+8u)-vec3(.0002)))||
       any(greaterThan(world,giWorldRead(b+11u)+vec3(.0002))))return uvec2(0);
    uint grid=b+giField[b+1u];
    if(grid+8u>giField.length()||giField[grid]!=0x4f474931u)return uvec2(0);
    ivec3 origin=ivec3(giField[grid+2u],giField[grid+3u],giField[grid+4u]);
    ivec3 dims=ivec3(giField[grid+5u],giField[grid+6u],giField[grid+7u]);
    ivec3 cell=ivec3(floor(world*4.0))-origin;
    if(any(lessThan(cell,ivec3(0)))||any(greaterThanEqual(cell,dims)))return uvec2(0);
    uint address=grid+8u+2u*uint(cell.x+dims.x*(cell.y+dims.y*cell.z));
    return uvec2(giField[address],giField[address+1u]);
}
bool giOrientedSurface(vec3 world,vec3 gn,vec3 normal,uint b,uvec2 masks,out vec3 energy){
    float best=1.e10;uint chosen=0xffffffffu;vec2 coord=vec2(0);
    while((masks.x|masks.y)!=0u){
        uint i;
        if(masks.x!=0u){i=uint(findLSB(masks.x));masks.x&=masks.x-1u;}
        else{i=32u+uint(findLSB(masks.y));masks.y&=masks.y-1u;}
        uint p=b+16u+16u*i;
        vec3 o=giWorldRead(p),u=giWorldRead(p+3u),v=giWorldRead(p+6u),n=giWorldRead(p+9u);
        if(dot(gn,n)<.9995||dot(normal,n)<.90)continue;
        vec3 d=world-o;float dist=abs(dot(d,n));
        if(dist>.00015||dist>=best)continue;
        vec2 len=vec2(length(u),length(v));
        vec2 uv=vec2(dot(d,u),dot(d,v))/(len*len);
        vec2 tol=vec2(.0001)/len;
        if(any(lessThan(uv,-tol))||any(greaterThan(uv,vec2(1)+tol)))continue;
        best=dist;chosen=p;coord=clamp(uv,vec2(0),vec2(1));
    }
    if(chosen==0xffffffffu)return false;
    uvec2 size=uvec2(giField[chosen+12u],giField[chosen+13u]);
    vec2 q=coord*vec2(size-uvec2(1));uvec2 a=uvec2(q),c=min(a+uvec2(1),size-uvec2(1));
    vec2 f=fract(q);uint data=b+giField[chosen+14u];energy=vec3(0);
    for(uint axis=0u;axis<3u;++axis){
        uint face=axis*2u+(normal[axis]<0.0?1u:0u);
        uint l=data+3u*face;
        vec3 e00=giWorldRead(l+18u*(a.y*size.x+a.x));
        vec3 e10=giWorldRead(l+18u*(a.y*size.x+c.x));
        vec3 e01=giWorldRead(l+18u*(c.y*size.x+a.x));
        vec3 e11=giWorldRead(l+18u*(c.y*size.x+c.x));
        energy+=mix(mix(e00,e10,f.x),mix(e01,e11,f.x),f.y)*(normal[axis]*normal[axis]);
    }
    return true;
}
uint giTriangleBase(vec3 world){
    uint b=giField[1u];
    if(giField[b]!=0x42534733u)return 0u;
    b+=giField[b+1u];
    if(giField[b]!=0x424f4731u)return 0u;
    b+=giField[b+1u];
    if(giField[b]!=0x4f474931u)return 0u;
    b+=giField[b+1u];
    if(b+16u>giField.length()||giField[b]!=0x42544732u)return 0u;
    if(any(lessThan(world,giWorldRead(b+8u)-vec3(.0002)))||
       any(greaterThan(world,giWorldRead(b+11u)+vec3(.0002))))return 0u;
    return b;
}
uint giTriangleIndex(uint n,uvec2 p){return p.y*(n+1u)-p.y*(p.y+1u)/2u+p.y+p.x;}
bool giTriangleEnergy(uint b,vec3 world,vec3 gn,vec3 normal,out vec3 energy){
    if(b==0u)return false;
    float best=1.e10;uint chosen=0xffffffffu;vec2 coord=vec2(0);
    for(uint i=0u;i<giField[b+2u];++i){
        uint p=b+16u+16u*i;
        vec3 o=giWorldRead(p),u=giWorldRead(p+3u),v=giWorldRead(p+6u),n=giWorldRead(p+9u);
        if(dot(gn,n)<.9995||dot(normal,n)<.80)continue;
        vec3 d=world-o;float dist=abs(dot(d,n));
        if(dist>.00015||dist>=best)continue;
        float area=dot(cross(u,v),n);
        vec2 uv=vec2(dot(cross(d,v),n),dot(cross(u,d),n))/area;
        // Tight physical barycentric edge tolerance, no rectangle extrapolation.
        vec3 tol=.00002*vec3(length(v),length(u),length(u-v))/area;
        if(uv.x< -tol.x||uv.y< -tol.y||uv.x+uv.y>1.0+tol.z)continue;
        uv=max(uv,vec2(0));uv/=max(1.0,uv.x+uv.y);
        best=dist;chosen=p;coord=uv;
    }
    if(chosen==0xffffffffu)return false;
    uint n=giField[chosen+12u],data=b+giField[chosen+13u];
    vec3 bary=max(vec3(1.0-coord.x-coord.y,coord),vec3(0));
    uint mode=giField[chosen+14u];
    bary=mode==2u?sqrt(bary):pow(bary,vec3(2.0/3.0));
    coord=bary.yz/dot(bary,vec3(1));
    coord/=max(1.0,coord.x+coord.y);
    vec2 q=coord*float(n);uvec2 p=uvec2(floor(q));vec2 f=fract(q);
    uvec2 a=p,c=p,d=p;vec3 w=vec3(1,0,0);
    if(p.x+p.y<n){
        if(f.x+f.y<=1.0||p.x+p.y==n-1u){
            c=p+uvec2(1,0);d=p+uvec2(0,1);w=vec3(max(0.0,1.0-f.x-f.y),f.x,f.y);
        }else{
            a=p+uvec2(1,1);c=p+uvec2(1,0);d=p+uvec2(0,1);w=vec3(f.x+f.y-1.0,1.0-f.y,1.0-f.x);
        }
    }
    w/=dot(w,vec3(1));
    energy=vec3(0);
    for(uint axis=0u;axis<3u;++axis){
        uint face=axis*2u+(normal[axis]<0.0?1u:0u),l=data+3u*face;
        vec3 e=giWorldRead(l+18u*giTriangleIndex(n,a))*w.x+
               giWorldRead(l+18u*giTriangleIndex(n,c))*w.y+
               giWorldRead(l+18u*giTriangleIndex(n,d))*w.z;
        energy+=e*(normal[axis]*normal[axis]);
    }
    return true;
}
vec3 giWorldBounce(vec3 world,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    vec3 chartEnergy=vec3(0);
    if(scene.giPolicy.w>2.5&&giSurfaceEnergy(world,geometricNormal,normal,chartEnergy))
        return chartEnergy*base*((1.0-metal)/3.14159265358979323846);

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
    uvec3 octant=min(uvec3(clamp(f*8.0-vec3(sub),vec3(0),vec3(1))*2.0),uvec3(1));
    uint fineChild=octant.x+2u*octant.y+4u*octant.z;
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
    uint qid=uint(gl_FragCoord.y)*uint(textureSize(depthTex,0).x)+uint(gl_FragCoord.x);
    uint pixels=uint(textureSize(depthTex,0).x)*uint(textureSize(depthTex,0).y);
    uint slot=queueResult[qid];
    uvec4 qa=uvec4(0),qb=uvec4(0);
    if(slot>0u&&slot<=(queueResult.length()-pixels)/8u){
        uint a=pixels+(slot-1u)*8u;
        qa=uvec4(queueResult[a],queueResult[a+1u],queueResult[a+2u],queueResult[a+3u]);
        qb=uvec4(queueResult[a+4u],queueResult[a+5u],queueResult[a+6u],queueResult[a+7u]);
    }
    bool reuse=(qa.w>>16u)==0x4251u && all(equal(qa.xyz,floatBitsToUint(world))) && all(equal(qb.xyz,floatBitsToUint(geometricNormal)));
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
                uint state=reuse?((qa.w>>(2u*k))&3u):giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*giField[5u],subDims.x*subDims.y*subDims.z,narrowBase==0xffffffffu?narrowBase:narrowBase+2u*k,fineChild,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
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
void main(){
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    float d=texelFetch(depthTex,pixel,0).r;
    float distance=scene.projection.y/((d<1.0?d:0.999999)-scene.projection.x);
    vec3 pos=scene.eye.xyz+cameraRay()*distance;
    vec3 ray=cameraRay();
    ivec2 extent=textureSize(depthTex,0);
    float zx=texelFetch(depthTex,ivec2(min(pixel.x^1,extent.x-1),pixel.y),0).r;
    float zy=texelFetch(depthTex,ivec2(pixel.x,min(pixel.y^1,extent.y-1)),0).r;
    float zc=d<1.0?d:.999999;
    zx=zx<1.0?zx:.999999;zy=zy<1.0?zy:.999999;
    float sx=(pixel.x&1)==0?1.0:-1.0,sy=(pixel.y&1)==0?1.0:-1.0;
    float ddx=-distance*(zx-zc)/(zx-scene.projection.x)*sx;
    float ddy=-distance*(zy-zc)/(zy-scene.projection.x)*sy;
    vec3 stepX=2.0*scene.projection.z*scene.rightScale.xyz;
    vec3 stepY=2.0*scene.projection.w*scene.upScale.xyz;
    vec3 dx=ray*ddx+stepX*(distance+sx*ddx);
    vec3 dy=ray*ddy+stepY*(distance+sy*ddy);
    float dz=max(abs(ddx),abs(ddy));
    // At a silhouette, the original paired sample may belong to another
    // object. Try the opposite one-sided derivative only where necessary.
    if(scene.areaPolicy.x>2.5&&dz>max(.04,distance*.025)&&d<1.0){
        ivec2 px=pixel-ivec2(int(sx),0),py=pixel-ivec2(0,int(sy));
        if(px.x>=0&&px.x<extent.x){
            float q=texelFetch(depthTex,px,0).r;
            if(q<1.0){
                float v=distance*(q-zc)/(q-scene.projection.x)*sx;
                if(abs(v)<abs(ddx)){ddx=v;dx=ray*v+stepX*(distance-sx*v);}
            }
        }
        if(py.y>=0&&py.y<extent.y){
            float q=texelFetch(depthTex,py,0).r;
            if(q<1.0){
                float v=distance*(q-zc)/(q-scene.projection.x)*sy;
                if(abs(v)<abs(ddy)){ddy=v;dy=ray*v+stepY*(distance-sy*v);}
            }
        }
        dz=max(abs(ddx),abs(ddy));
    }
    vec3 gn=cross(dx,dy);
    if(dz>max(.04,distance*.025)||dot(gn,gn)<1e-14)gn=vec3(0);
    else gn=normalize(gn);
    if(d>=1.0){result=vec4(0);return;}
    vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);
    vec3 normal=normalize(n.xyz);
    vec3 g=dot(gn,gn)<.5?normal:gn;
    if(dot(g,normal)<0)g=-g;
    vec4 em=texelFetch(emissionTex,pixel,0);
    float leaf=scene.giPolicy.x>0.5?clamp(em.a-1.0,0.0,.5):0.0;
    vec3 indirect=vec3(0);
    if(scene.giPolicy.x>0.5){
        uint orientedBase=0u;
        uvec2 candidates=giOrientedCandidates(pos,orientedBase);
        vec3 primitive=vec3(0);
        uint triangleBase=giTriangleBase(pos);
        if((candidates.x|candidates.y)!=0u||triangleBase!=0u){
        vec4 slopes=texelFetch(rasterPlaneTex,pixel,0);
        if(slopes.w>.5&&!any(isnan(slopes))&&!any(isinf(slopes))){
            vec2 zder=-distance*(slopes.xy*(1.0/1024.0))/(d-scene.projection.x);
            vec3 X=ray*zder.x+stepX*distance,Y=ray*zder.y+stepY*distance;
            vec3 crossN=cross(X,Y);
            if(!any(isnan(crossN))&&!any(isinf(crossN))&&dot(crossN,crossN)>1.e-14){
                primitive=normalize(crossN);if(dot(primitive,normal)<0)primitive=-primitive;
            }
        }
        }
        vec3 oriented;
        if(dot(primitive,primitive)>.5&&giOrientedSurface(pos,primitive,normal,orientedBase,candidates,oriented))
            indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);
        else if(dot(primitive,primitive)>.5&&giTriangleEnergy(triangleBase,pos,primitive,normal,oriented))
            indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);
        else indirect=giWorldBounce(pos,normal,g,a.rgb,a.a);
        indirect+=mix(outdoorSky(pos,normal,a.rgb,a.a),outdoorSky(pos,-normal,a.rgb,a.a),leaf);
    }
    result=vec4(shadePbr(a.rgb,a.a,normal,n.w,cameraRay(),distance,gn,leaf)+em.rgb+indirect,distance);
}
)BH"
