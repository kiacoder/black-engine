R"BH(#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x=64) in;
layout(std430,binding=0) readonly buffer Field{uint giField[];};
layout(binding=1) uniform texture2D depthTex;
layout(binding=2) uniform texture2D normalTex;
layout(binding=7) uniform texture2D albedoTex;
layout(binding=8) uniform texture2D rasterPlaneTex;
layout(set=0,binding=6,std140) uniform CameraLights {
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
layout(std430,binding=3) buffer Keys{uint keys[];};
layout(std430,binding=4) buffer Histogram{uint hist[];};
layout(std430,binding=5) buffer Result{uint results[];};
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
    if(true){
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

vec3 giWorldRead(uint p){return vec3(F(giField[p]),F(giField[p+1u]),F(giField[p+2u]));}

vec3 cameraRay(ivec2 pixel){
    vec2 ndc=(vec2(pixel)+vec2(.5))*scene.projection.zw*2.0-1.0;
    return scene.forwardDir.xyz+ndc.x*scene.rightScale.xyz+ndc.y*scene.upScale.xyz;
}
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
bool reconstruct(ivec2 pixel,out vec3 world,out vec3 geometricNormal){
    float d=texelFetch(depthTex,pixel,0).r;if(d>=1.0)return false;
    float distance=scene.projection.y/((d<1.0?d:0.999999)-scene.projection.x);
    vec3 pos=scene.eye.xyz+cameraRay(pixel)*distance;
    vec3 gridOrigin=giWorldRead(8u),gridSpacing=giWorldRead(12u);
    uint packedDims=giField[15u];uvec3 gridDims=uvec3(packedDims&255u,(packedDims>>8u)&255u,(packedDims>>16u)&255u);
    vec3 uvw=(pos-gridOrigin)/gridSpacing,edge=vec3(.03)/gridSpacing;
    if(any(lessThan(uvw,-edge))||any(greaterThan(uvw,vec3(gridDims-uvec3(1))+edge)))return false;
    vec3 ray=cameraRay(pixel);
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
    vec4 a=texelFetch(albedoTex,pixel,0),n=texelFetch(normalTex,pixel,0);
    vec3 normal=normalize(n.xyz);
    vec3 g=dot(gn,gn)<.5?normal:gn;
    if(dot(g,normal)<0)g=-g;
    if(scene.giPolicy.x<=.5)return false;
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
    if(dot(primitive,primitive)>.5&&giOrientedSurface(pos,primitive,normal,orientedBase,candidates,oriented))return false;
    if(dot(primitive,primitive)>.5&&giTriangleEnergy(triangleBase,pos,primitive,normal,oriented))return false;
    if(a.a>=.999||dot(a.rgb,a.rgb)<=3e-12)return false;
    if(scene.giPolicy.w>2.5&&giSurfaceEnergy(pos,g,normal,oriented))return false;
    world=pos;geometricNormal=g;return true;
}

void main(){
 uint id=gl_GlobalInvocationID.x;if(id>=uint(textureSize(depthTex,0).x*textureSize(depthTex,0).y))return;
 keys[id]=0xffffffffu;results[id]=0u;
 vec3 world,geometricNormal;if(!reconstruct(ivec2(int(id)%textureSize(depthTex,0).x,int(id)/textureSize(depthTex,0).x),world,geometricNormal))return;
    vec3 origin=giWorldRead(8u),spacing=giWorldRead(12u);
    uint packed=giField[15u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bvec3 below=lessThan(u,vec3(0)),above=greaterThan(u,vec3(dims-uvec3(1)));
    bool edgeReceiver=any(below)||any(above);
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return;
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

 uint idx=(si.z*subDims.y+si.y)*subDims.x+si.x,mask=start+96u*giField[5u];
 uint table=mask+subDims.x*subDims.y*subDims.z,full=0u,cost=0u,unknown=0u;
 for(uint k=0u;k<8u;++k){
  float wx=(k&1u)!=0u?f.x:1.0-f.x,wy=(k&2u)!=0u?f.y:1.0-f.y,wz=(k&4u)!=0u?f.z:1.0-f.z;
  if(wx*wy*wz<=0.0||((cert>>(2u*k))&3u)!=0u)continue;
  ++unknown;uint ray=idx*8u+k,entry=table+2u*ray,count=giField[entry+1u];
  if(count==0xffffffffu){++full;continue;}
  uint base=giField[giField.length()-1u],rid=giField[base+8u+ray];
  if(rid!=0u)count=giField[base+8u+giField[base+2u]+16u*(rid-1u)+2u*fineChild+1u];
  cost+=count;
 }
 if(unknown==0u)return;
 uint key=(full*8u+min(cost/32u,7u))*32u+(idx&31u);
 keys[id]=key;atomicAdd(hist[key],1u);
}
)BH"
