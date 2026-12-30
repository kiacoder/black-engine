#pragma once
namespace black::horizon::shaders {
inline constexpr char kGiWorldTexturedPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; float2 uv : TEXCOORD0; float2 receiverClipZW : TEXCOORD3; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
Texture2D<float> pointShadowDepth:register(t14);
StructuredBuffer<uint> pointTable:register(t15);
float PointShadowVisibilityV1(float3 q,float3 planeNormal,uint pointOffset){
    float4 pointLightRadius=float4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    float4 pointProjection=float4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uint4 pointLayout=uint4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uint4 pointSlots0=uint4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uint4 pointSlots1=uint4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    float3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    float2 p;
    if(f==0u)p=float2(-q.z,q.y);else if(f==1u)p=float2(q.z,q.y);
    else if(f==2u)p=float2(q.x,-q.z);else if(f==3u)p=float2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=float2(-q.x,q.y);
    float2 uv=0.5+float2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    int2 local=clamp(int2(floor(uv*tile)),int2(0,0),int2(tile-1,tile-1));
    int2 base=int2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=pointShadowDepth.Load(int3(base+local,0))?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    float2 center=uv*tile-0.5;
    int2 origin=int2(floor(center));
    float2 t=frac(center);
    float2 gradient=float2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            float2 planeXY;
            if(f==0u)planeXY=float2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=float2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=float2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=float2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=float2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*float2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        int2 tap=clamp(origin+int2(x,y),int2(0,0),int2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,float2(tap)-center),-0.002,0.002)-pointProjection.z<=pointShadowDepth.Load(int3(base+tap,0))?1.0:0.0);
    }
    return visibility;
}
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base,float3 gn){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        float3 relative=-delta.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        float3 planeNormal=gn.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        float3 gn=cross(ddx(pos),ddy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 clipParams;uint4 tableLayout;float4 lightRight;float4 lightUp;float4 lightDepth;float4 levels[4];uint4 slots[16];float4 shadowProjection;float4 shadowViewport;float4 worldX;float4 worldY;float4 worldZ;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float2 xy=float2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(float4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    float2 sx=ddx(xy),sy=ddy(xy);
    float zx=ddx(z),zy=ddy(z),det=sx.x*sy.y-sx.y*sy.x;
    float3 normalDx=ddx(worldNormal),normalDy=ddy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    // Quad helper interpolation can collapse on a finite silhouette.
    // Pull same-primitive attributes at quarter-pixel offsets. Perspective
    // interpolation of clip z,w recovers the local device depth by ratio.
    if(abs(det)<=1.e-8||normalVariation<1.e-6){
        float3 nx=2.0*(EvaluateAttributeSnapped(worldNormal,int2(4,0))-EvaluateAttributeSnapped(worldNormal,int2(-4,0)));
        float3 ny=2.0*(EvaluateAttributeSnapped(worldNormal,int2(0,4))-EvaluateAttributeSnapped(worldNormal,int2(0,-4)));
        if(length(nx)+length(ny)>1.e-6){
            float2 xp=EvaluateAttributeSnapped(receiverClipZW,int2(4,0));
            float2 xm=EvaluateAttributeSnapped(receiverClipZW,int2(-4,0));
            float2 yp=EvaluateAttributeSnapped(receiverClipZW,int2(0,4));
            float2 ym=EvaluateAttributeSnapped(receiverClipZW,int2(0,-4));
            float4 w=float4(xp.y,xm.y,yp.y,ym.y);
            if(all(abs(w)>1.e-8)&&all(abs(w)<1.e20)){
                float4 depths=float4(xp.x,xm.x,yp.x,ym.x)/w;
                if(all(abs(depths+shadowProjection.z)>1.e-8)&&all(abs(depths)<1.e6)){
                    float3 cx=2.0*(receiverCoordinate(px+.25,py,depths.x)-receiverCoordinate(px-.25,py,depths.y));
                    float3 cy=2.0*(receiverCoordinate(px,py+.25,depths.z)-receiverCoordinate(px,py-.25,depths.w));
                    sx=float2(dot(cx,lightRight.xyz),dot(cx,lightUp.xyz));
            sy=float2(dot(cy,lightRight.xyz),dot(cy,lightUp.xyz));
            zx=dot(cx,lightDepth.xyz);zy=dot(cy,lightDepth.xyz);
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0,0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;

    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float2 normalSlope=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    float2 nsx=(-float2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    float2 nsy=(-float2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        float2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        float2 f=xy/size-page;
        float2 uv=float2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        int2 pixel=int2(floor(uv)),base=int2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        float2 slope=float2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            int2 t=clamp(pixel+int2(x,y),int2(0,0),int2(int(physical)-1,int(physical)-1));
            float2 tapOffset=float2(t)+float2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                float2 dq=float2(tapOffset.x,-tapOffset.y)*texel;
                float planeDepthDelta=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
            }
            float stored=sunShadow.Load(int3(base+t,0));
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                float2 delta=abs(float2(pixel+int2(x,y))+float2(.5,.5)-uv);
                float2 w=max(float2(0,0),float2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
float3 giLoad3(uint p){return float3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(float3 lo,float3 hi,float3 o,float3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
}
bool giTriHit(uint p,float3 o,float3 d,float mn,float mx,out float t){
    float3 a=giLoad3(p),e1=giLoad3(p+4u)-a,e2=giLoad3(p+8u)-a;
    float3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    float3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    float3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}


// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(float3 o,float3 d,float distance,inout uint nt,inout uint tt){
    uint n=0u;
    [loop] while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        [loop] for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
float3 giWorldRead(uint p){return float3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
float3 giWorldBounce(float px,float py,float depth,float3 normal,float3 geometricNormal,float3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return float3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uint3 dims=uint3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    float3 u=(world-origin)/spacing;
    float3 margin=float3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(u<float3(0,0,0))||any(u>float3(dims-uint3(1,1,1)));
    if(any(u< -margin)||any(u>float3(dims-uint3(1,1,1))+margin))return float3(0,0,0);
    u=clamp(u,float3(0,0,0),float3(dims-uint3(1,1,1)));
    uint3 cell=min(uint3(u),dims-uint3(2,2,2));
    float3 f=u-float3(cell);
    uint3 sub=min(uint3(f*8.0),uint3(7,7,7));
    uint3 subDims=(dims-uint3(1,1,1))*8u;
    uint3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    float3 rayOrigin=world+normalize(geometricNormal)*bias;
    float3 energy=float3(0,0,0);
    float coverage=0.0,unresolvedWeight=0.0;
    uint nt=0u,tt=0u;
    // Continuous tensor-product weights remove artificial tetrahedral planes.
    // All eight corners share the same face interpolation across grid cells.
    [loop] for(uint k=0u;k<8u;++k){
        uint3 corner=cell+uint3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float wx=(k&1u)!=0u?f.x:1.0-f.x;
        float wy=(k&2u)!=0u?f.y:1.0-f.y;
        float wz=(k&4u)!=0u?f.z:1.0-f.z;
        float w=wx*wy*wz;
        if(w<=0.0)continue;
        uint visibility=(cert>>(2u*k))&3u;
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            float3 delta=origin+spacing*float3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
            }
        }
        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
        for(uint a=0u;a<3u;++a){
            float nw=normal[a]*normal[a];
            if(nw>1e-8){
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                float3 lobe=giWorldRead(start+l);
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
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float2 uvDx=ddx(input.uv),uvDy=ddy(input.uv);
    bool useMip=(uint(roughnessEnvScale.w)&1u)!=0u;
    float3 n=normalize(input.normal);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;
    float3 v=normalize(viewDirection.xyz);
    if((uint(roughnessEnvScale.w)&4u)!=0u){
        float3 ray=float3((input.position.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-input.position.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-float3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=(useMip?albedoTexture.SampleGrad(albedoSampler,input.uv,uvDx,uvDy):albedoTexture.SampleLevel(albedoSampler,input.uv,0));
    float coverageAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5 &&
        coverageAlpha<alphaPolicy.y) discard;
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=(useMip?metallicRoughnessTexture.SampleGrad(metallicRoughnessSampler,input.uv,uvDx,uvDy):metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0));
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    // Straight-alpha approximation: F reflects the sky, the remaining
    // opacity is a small tinted scatter term. Transmission is destination
    // color; no opaque-buffer sampling, refraction, or colored shadows.
    if((uint(roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-saturate(dot(n,v)),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=saturate(rough)*3;
        float3 dir=reflect(-v,n);
        float3 rad=lerp(environment.SampleLevel(environmentSampler,dir,floor(mip)).rgb,
            environment.SampleLevel(environmentSampler,dir,ceil(mip)).rgb,frac(mip));
        return float4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
    }
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(input.position.x,input.position.y,input.position.z,n,(dot(n,input.normal)<0.0?-input.normal:input.normal),base,metal);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        if((uint(roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=environment.SampleLevel(environmentSampler,float3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                environment.SampleLevel(environmentSampler,float3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                environment.SampleLevel(environmentSampler,float3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(roughnessEnvScale.w)&16u)!=0u)incoming*=lerp(float3(.38,.32,.23),float3(1,1,1),saturate(n.y*.5+.5));
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
        if((uint(roughnessEnvScale.w)&128u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float mip=saturate(rough)*3.0;
            float3 reflected=reflect(-v,n);
            float3 rad=lerp(environment.SampleLevel(environmentSampler,reflected,floor(mip)).rgb,
                environment.SampleLevel(environmentSampler,reflected,ceil(mip)).rgb,frac(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(roughnessEnvScale.w)&32u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            float3 env=environment.SampleLevel(environmentSampler,n,0).rgb;
            float3 radiance=env*lerp(float3(.28,.23,.16),lerp(float3(.48,.77,1.25),float3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*roughnessEnvScale.y;
        }
    }
    if((uint(roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=saturate(input.color.r);
    float outputAlpha=alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";
inline constexpr char kGiWorldTexturedPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    if((uint(params.roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-clamp(dot(n,v),0.0,1.0),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=clamp(rough,0.0,1.0)*3;
        vec3 dir=reflect(-v,n);
        vec3 rad=mix(textureLod(environment,dir,floor(mip)).rgb,
            textureLod(environment,dir,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,dir,rough,rad);
        outColor=vec4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
        return;
    }
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldTexturedNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    if((uint(params.roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-clamp(dot(n,v),0.0,1.0),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=clamp(rough,0.0,1.0)*3;
        vec3 dir=reflect(-v,n);
        vec3 rad=mix(textureLod(environment,dir,floor(mip)).rgb,
            textureLod(environment,dir,ceil(mip)).rgb,fract(mip));
        outColor=vec4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
        return;
    }
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldTexturedCandidatesPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    if((uint(params.roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-clamp(dot(n,v),0.0,1.0),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=clamp(rough,0.0,1.0)*3;
        vec3 dir=reflect(-v,n);
        vec3 rad=mix(textureLod(environment,dir,floor(mip)).rgb,
            textureLod(environment,dir,ceil(mip)).rgb,fract(mip));
        outColor=vec4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
        return;
    }
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldTexturedCandidatesReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495739u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    if((uint(params.roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-clamp(dot(n,v),0.0,1.0),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=clamp(rough,0.0,1.0)*3;
        vec3 dir=reflect(-v,n);
        vec3 rad=mix(textureLod(environment,dir,floor(mip)).rgb,
            textureLod(environment,dir,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,dir,rough,rad);
        outColor=vec4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
        return;
    }
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldTexturedPenumbraPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    if((uint(params.roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-clamp(dot(n,v),0.0,1.0),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=clamp(rough,0.0,1.0)*3;
        vec3 dir=reflect(-v,n);
        vec3 rad=mix(textureLod(environment,dir,floor(mip)).rgb,
            textureLod(environment,dir,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,dir,rough,rad);
        outColor=vec4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
        return;
    }
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldTexturedPenumbraNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    if((uint(params.roughnessEnvScale.w)&1024u)!=0u){
        float f=.04+.96*pow(1-clamp(dot(n,v),0.0,1.0),5);
        float a=f+(1-f)*coverageAlpha;
        float mip=clamp(rough,0.0,1.0)*3;
        vec3 dir=reflect(-v,n);
        vec3 rad=mix(textureLod(environment,dir,floor(mip)).rgb,
            textureLod(environment,dir,ceil(mip)).rgb,fract(mip));
        outColor=vec4((rad*f+base*(1-f)*coverageAlpha)/max(a,1.e-6),a);
        return;
    }
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalPixelHlsl[] = R"BH(
struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tangent : TEXCOORD1;
    float tangentSign : TEXCOORD2;
 float2 receiverClipZW : TEXCOORD3; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
Texture2D normalTexture : register(t6);
SamplerState normalSampler : register(s6);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);

StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
Texture2D<float> pointShadowDepth:register(t14);
StructuredBuffer<uint> pointTable:register(t15);
float PointShadowVisibilityV1(float3 q,float3 planeNormal,uint pointOffset){
    float4 pointLightRadius=float4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    float4 pointProjection=float4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uint4 pointLayout=uint4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uint4 pointSlots0=uint4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uint4 pointSlots1=uint4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    float3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    float2 p;
    if(f==0u)p=float2(-q.z,q.y);else if(f==1u)p=float2(q.z,q.y);
    else if(f==2u)p=float2(q.x,-q.z);else if(f==3u)p=float2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=float2(-q.x,q.y);
    float2 uv=0.5+float2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    int2 local=clamp(int2(floor(uv*tile)),int2(0,0),int2(tile-1,tile-1));
    int2 base=int2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=pointShadowDepth.Load(int3(base+local,0))?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    float2 center=uv*tile-0.5;
    int2 origin=int2(floor(center));
    float2 t=frac(center);
    float2 gradient=float2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            float2 planeXY;
            if(f==0u)planeXY=float2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=float2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=float2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=float2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=float2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*float2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        int2 tap=clamp(origin+int2(x,y),int2(0,0),int2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,float2(tap)-center),-0.002,0.002)-pointProjection.z<=pointShadowDepth.Load(int3(base+tap,0))?1.0:0.0);
    }
    return visibility;
}
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base,float3 gn){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        float3 relative=-delta.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        float3 planeNormal=gn.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        float3 gn=cross(ddx(pos),ddy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 clipParams;uint4 tableLayout;float4 lightRight;float4 lightUp;float4 lightDepth;float4 levels[4];uint4 slots[16];float4 shadowProjection;float4 shadowViewport;float4 worldX;float4 worldY;float4 worldZ;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float2 xy=float2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(float4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    float2 sx=ddx(xy),sy=ddy(xy);
    float zx=ddx(z),zy=ddy(z),det=sx.x*sy.y-sx.y*sy.x;
    float3 normalDx=ddx(worldNormal),normalDy=ddy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    // Quad helper interpolation can collapse on a finite silhouette.
    // Pull same-primitive attributes at quarter-pixel offsets. Perspective
    // interpolation of clip z,w recovers the local device depth by ratio.
    if(abs(det)<=1.e-8||normalVariation<1.e-6){
        float3 nx=2.0*(EvaluateAttributeSnapped(worldNormal,int2(4,0))-EvaluateAttributeSnapped(worldNormal,int2(-4,0)));
        float3 ny=2.0*(EvaluateAttributeSnapped(worldNormal,int2(0,4))-EvaluateAttributeSnapped(worldNormal,int2(0,-4)));
        if(length(nx)+length(ny)>1.e-6){
            float2 xp=EvaluateAttributeSnapped(receiverClipZW,int2(4,0));
            float2 xm=EvaluateAttributeSnapped(receiverClipZW,int2(-4,0));
            float2 yp=EvaluateAttributeSnapped(receiverClipZW,int2(0,4));
            float2 ym=EvaluateAttributeSnapped(receiverClipZW,int2(0,-4));
            float4 w=float4(xp.y,xm.y,yp.y,ym.y);
            if(all(abs(w)>1.e-8)&&all(abs(w)<1.e20)){
                float4 depths=float4(xp.x,xm.x,yp.x,ym.x)/w;
                if(all(abs(depths+shadowProjection.z)>1.e-8)&&all(abs(depths)<1.e6)){
                    float3 cx=2.0*(receiverCoordinate(px+.25,py,depths.x)-receiverCoordinate(px-.25,py,depths.y));
                    float3 cy=2.0*(receiverCoordinate(px,py+.25,depths.z)-receiverCoordinate(px,py-.25,depths.w));
                    sx=float2(dot(cx,lightRight.xyz),dot(cx,lightUp.xyz));
            sy=float2(dot(cy,lightRight.xyz),dot(cy,lightUp.xyz));
            zx=dot(cx,lightDepth.xyz);zy=dot(cy,lightDepth.xyz);
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0,0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;

    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float2 normalSlope=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    float2 nsx=(-float2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    float2 nsy=(-float2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        float2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        float2 f=xy/size-page;
        float2 uv=float2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        int2 pixel=int2(floor(uv)),base=int2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        float2 slope=float2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            int2 t=clamp(pixel+int2(x,y),int2(0,0),int2(int(physical)-1,int(physical)-1));
            float2 tapOffset=float2(t)+float2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                float2 dq=float2(tapOffset.x,-tapOffset.y)*texel;
                float planeDepthDelta=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
            }
            float stored=sunShadow.Load(int3(base+t,0));
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                float2 delta=abs(float2(pixel+int2(x,y))+float2(.5,.5)-uv);
                float2 w=max(float2(0,0),float2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(float2 dx,float2 dy,out float2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    float2 e1=float2(b,major2-a),e2=float2(major2-c,b);
    float2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):float2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
float3 giLoad3(uint p){return float3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(float3 lo,float3 hi,float3 o,float3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
}
bool giTriHit(uint p,float3 o,float3 d,float mn,float mx,out float t){
    float3 a=giLoad3(p),e1=giLoad3(p+4u)-a,e2=giLoad3(p+8u)-a;
    float3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    float3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    float3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}


// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(float3 o,float3 d,float distance,inout uint nt,inout uint tt){
    uint n=0u;
    [loop] while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        [loop] for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
float3 giWorldRead(uint p){return float3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
float3 giWorldBounce(float px,float py,float depth,float3 normal,float3 geometricNormal,float3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return float3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uint3 dims=uint3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    float3 u=(world-origin)/spacing;
    float3 margin=float3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(u<float3(0,0,0))||any(u>float3(dims-uint3(1,1,1)));
    if(any(u< -margin)||any(u>float3(dims-uint3(1,1,1))+margin))return float3(0,0,0);
    u=clamp(u,float3(0,0,0),float3(dims-uint3(1,1,1)));
    uint3 cell=min(uint3(u),dims-uint3(2,2,2));
    float3 f=u-float3(cell);
    uint3 sub=min(uint3(f*8.0),uint3(7,7,7));
    uint3 subDims=(dims-uint3(1,1,1))*8u;
    uint3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    float3 rayOrigin=world+normalize(geometricNormal)*bias;
    float3 energy=float3(0,0,0);
    float coverage=0.0,unresolvedWeight=0.0;
    uint nt=0u,tt=0u;
    // Continuous tensor-product weights remove artificial tetrahedral planes.
    // All eight corners share the same face interpolation across grid cells.
    [loop] for(uint k=0u;k<8u;++k){
        uint3 corner=cell+uint3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float wx=(k&1u)!=0u?f.x:1.0-f.x;
        float wy=(k&2u)!=0u?f.y:1.0-f.y;
        float wz=(k&4u)!=0u?f.z:1.0-f.z;
        float w=wx*wy*wz;
        if(w<=0.0)continue;
        uint visibility=(cert>>(2u*k))&3u;
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            float3 delta=origin+spacing*float3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
            }
        }
        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
        for(uint a=0u;a<3u;++a){
            float nw=normal[a]*normal[a];
            if(nw>1e-8){
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                float3 lobe=giWorldRead(start+l);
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
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float2 uvDx=ddx(input.uv),uvDy=ddy(input.uv);
    bool useMip=(uint(roughnessEnvScale.w)&1u)!=0u;
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=(useMip?normalTexture.SampleGrad(normalSampler,input.uv,uvDx,uvDy):normalTexture.SampleLevel(normalSampler,input.uv,0)).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    float4 packedDetail=float4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(input.uv-float2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(roughnessEnvScale.w)&8192u)!=0u){
            float2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=float4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    float2 q=input.uv*56.0+span*offset;
                    packedDetail+=metallicRoughnessTexture.SampleLevel(metallicRoughnessSampler,q,detailLod)*invTaps;
                    microY+=normalTexture.SampleLevel(normalSampler,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=float4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                float2 q=input.uv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=metallicRoughnessTexture.SampleLevel(metallicRoughnessSampler,q,detailLod)*0.25;
                microY+=normalTexture.SampleLevel(normalSampler,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=metallicRoughnessTexture.SampleGrad(metallicRoughnessSampler,input.uv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(roughnessEnvScale.w)&4096u)!=0u) microY=normalTexture.SampleGrad(normalSampler,input.uv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(roughnessEnvScale.w)&4096u)!=0u){
            float2 microSlope=(float2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(float3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    if((uint(roughnessEnvScale.w)&4u)!=0u){
        float3 ray=float3((input.position.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-input.position.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-float3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=(useMip?albedoTexture.SampleGrad(albedoSampler,input.uv,uvDx,uvDy):albedoTexture.SampleLevel(albedoSampler,input.uv,0));
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    if((uint(roughnessEnvScale.w)&2048u)!=0u)base=saturate(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85));
    float4 mr=(useMip?metallicRoughnessTexture.SampleGrad(metallicRoughnessSampler,input.uv,uvDx,uvDy):metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0));
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && (nv>0.0 || (frontFace && alphaPolicy.z<0.5 && (uint(roughnessEnvScale.w)&4u)!=0u)) && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(input.position.x,input.position.y,input.position.z,n,(dot(n,input.normal)<0.0?-input.normal:input.normal),base,metal);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        if((uint(roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=environment.SampleLevel(environmentSampler,float3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                environment.SampleLevel(environmentSampler,float3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                environment.SampleLevel(environmentSampler,float3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(roughnessEnvScale.w)&16u)!=0u)incoming*=lerp(float3(.38,.32,.23),float3(1,1,1),saturate(n.y*.5+.5));
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
        if((uint(roughnessEnvScale.w)&128u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float mip=saturate(rough)*3.0;
            float3 reflected=reflect(-v,n);
            float3 rad=lerp(environment.SampleLevel(environmentSampler,reflected,floor(mip)).rgb,
                environment.SampleLevel(environmentSampler,reflected,ceil(mip)).rgb,frac(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(roughnessEnvScale.w)&32u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            float3 env=environment.SampleLevel(environmentSampler,n,0).rgb;
            float3 radiance=env*lerp(float3(.28,.23,.16),lerp(float3(.48,.77,1.25),float3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*roughnessEnvScale.y;
        }
    }
    if((uint(roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=saturate(input.color.r);
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(vec2 dx,vec2 dy,out vec2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    vec2 e1=vec2(b,major2-a),e2=vec2(major2-c,b);
    vec2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):vec2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    vec4 packedDetail=vec4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(fragUv-vec2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(params.roughnessEnvScale.w)&8192u)!=0u){
            vec2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(params.roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    vec2 q=fragUv*56.0+span*offset;
                    packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*invTaps;
                    microY+=textureLod(normalTexture,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                vec2 q=fragUv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*0.25;
                microY+=textureLod(normalTexture,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=textureGrad(metallicRoughnessTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(params.roughnessEnvScale.w)&4096u)!=0u) microY=textureGrad(normalTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(params.roughnessEnvScale.w)&4096u)!=0u){
            vec2 microSlope=(vec2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(vec3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u)base=clamp(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85),0.0,1.0);
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(vec2 dx,vec2 dy,out vec2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    vec2 e1=vec2(b,major2-a),e2=vec2(major2-c,b);
    vec2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):vec2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    vec4 packedDetail=vec4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(fragUv-vec2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(params.roughnessEnvScale.w)&8192u)!=0u){
            vec2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(params.roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    vec2 q=fragUv*56.0+span*offset;
                    packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*invTaps;
                    microY+=textureLod(normalTexture,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                vec2 q=fragUv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*0.25;
                microY+=textureLod(normalTexture,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=textureGrad(metallicRoughnessTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(params.roughnessEnvScale.w)&4096u)!=0u) microY=textureGrad(normalTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(params.roughnessEnvScale.w)&4096u)!=0u){
            vec2 microSlope=(vec2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(vec3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u)base=clamp(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85),0.0,1.0);
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalCandidatesPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(vec2 dx,vec2 dy,out vec2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    vec2 e1=vec2(b,major2-a),e2=vec2(major2-c,b);
    vec2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):vec2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    vec4 packedDetail=vec4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(fragUv-vec2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(params.roughnessEnvScale.w)&8192u)!=0u){
            vec2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(params.roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    vec2 q=fragUv*56.0+span*offset;
                    packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*invTaps;
                    microY+=textureLod(normalTexture,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                vec2 q=fragUv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*0.25;
                microY+=textureLod(normalTexture,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=textureGrad(metallicRoughnessTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(params.roughnessEnvScale.w)&4096u)!=0u) microY=textureGrad(normalTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(params.roughnessEnvScale.w)&4096u)!=0u){
            vec2 microSlope=(vec2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(vec3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u)base=clamp(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85),0.0,1.0);
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalCandidatesReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(vec2 dx,vec2 dy,out vec2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    vec2 e1=vec2(b,major2-a),e2=vec2(major2-c,b);
    vec2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):vec2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495739u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    vec4 packedDetail=vec4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(fragUv-vec2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(params.roughnessEnvScale.w)&8192u)!=0u){
            vec2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(params.roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    vec2 q=fragUv*56.0+span*offset;
                    packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*invTaps;
                    microY+=textureLod(normalTexture,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                vec2 q=fragUv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*0.25;
                microY+=textureLod(normalTexture,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=textureGrad(metallicRoughnessTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(params.roughnessEnvScale.w)&4096u)!=0u) microY=textureGrad(normalTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(params.roughnessEnvScale.w)&4096u)!=0u){
            vec2 microSlope=(vec2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(vec3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u)base=clamp(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85),0.0,1.0);
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalPenumbraPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(vec2 dx,vec2 dy,out vec2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    vec2 e1=vec2(b,major2-a),e2=vec2(major2-c,b);
    vec2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):vec2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    vec4 packedDetail=vec4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(fragUv-vec2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(params.roughnessEnvScale.w)&8192u)!=0u){
            vec2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(params.roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    vec2 q=fragUv*56.0+span*offset;
                    packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*invTaps;
                    microY+=textureLod(normalTexture,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                vec2 q=fragUv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*0.25;
                microY+=textureLod(normalTexture,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=textureGrad(metallicRoughnessTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(params.roughnessEnvScale.w)&4096u)!=0u) microY=textureGrad(normalTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(params.roughnessEnvScale.w)&4096u)!=0u){
            vec2 microSlope=(vec2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(vec3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u)base=clamp(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85),0.0,1.0);
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldNormalPenumbraNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}

void PackedFootprintV1(vec2 dx,vec2 dy,out vec2 span,out float lod) {
    float a=dx.x*dx.x+dy.x*dy.x;
    float b=dx.x*dx.y+dy.x*dy.y;
    float c=dx.y*dx.y+dy.y*dy.y;
    float major2=max(0.5*(a+c+sqrt(max((a-c)*(a-c)+4.0*b*b,0.0))),1.e-16);
    float det=dx.x*dy.y-dx.y*dy.x;
    float minor2=min(det*det/major2,major2);
    vec2 e1=vec2(b,major2-a),e2=vec2(major2-c,b);
    vec2 axis=dot(e1,e1)>dot(e2,e2)?e1:e2;
    float axis2=dot(axis,axis);
    axis=axis2>1.e-30?axis/sqrt(max(axis2,1.e-30)):vec2(1.0,0.0);
    float width=max(max(sqrt(minor2),sqrt(major2)*0.25),1.0/2048.0);
    span=axis*sqrt(max(major2-width*width,0.0));
    lod=log2(width*2048.0);
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    vec4 packedDetail=vec4(0.5,0.0,0.0,128.0/255.0);
    float detailWeight=0.0;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u){
        detailWeight=1.0-smoothstep(36.0/168.0,48.0/168.0,length(fragUv-vec2(0.5,0.5)));
        float microY=128.0/255.0;
        if((uint(params.roughnessEnvScale.w)&8192u)!=0u){
            vec2 span;float detailLod;
            PackedFootprintV1(uvDx*56.0,uvDy*56.0,span,detailLod);
            if((uint(params.roughnessEnvScale.w)&16384u)!=0u){
                float ratio=length(span)*2048.0*exp2(-detailLod);
                int taps=ratio<=0.5?1:(ratio<=1.5?2:4);
                float center=0.25*smoothstep(0.5,1.5,ratio);
                float split=0.125*smoothstep(1.5,2.5,ratio);
                float invTaps=1.0/float(taps);
                packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
                for(int i=0;i<taps;++i){
                    float offset=taps==1?0.0:(taps==2?(i==0?-center:center):((i<2?-center:center)+(i%2==0?-split:split)));
                    vec2 q=fragUv*56.0+span*offset;
                    packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*invTaps;
                    microY+=textureLod(normalTexture,q,detailLod).a*invTaps;
                }
            }else{
            packedDetail=vec4(0.0,0.0,0.0,0.0);microY=0.0;
            for(int i=0;i<4;++i){
                vec2 q=fragUv*56.0+span*((float(i)+0.5)*0.25-0.5);
                packedDetail+=textureLod(metallicRoughnessTexture,q,detailLod)*0.25;
                microY+=textureLod(normalTexture,q,detailLod).a*0.25;
            }
            }
        }else{
        packedDetail=textureGrad(metallicRoughnessTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0);
            if((uint(params.roughnessEnvScale.w)&4096u)!=0u) microY=textureGrad(normalTexture,fragUv*56.0,uvDx*56.0,uvDy*56.0).a;
        }
        if((uint(params.roughnessEnvScale.w)&4096u)!=0u){
            vec2 microSlope=(vec2(packedDetail.a,microY)*255.0-128.0)/127.0;
            tangentNormal=normalize(vec3(tangentNormal.xy+microSlope*(0.85*detailWeight)*max(tangentNormal.z,0.0),tangentNormal.z));
        }
    }
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    if((uint(params.roughnessEnvScale.w)&2048u)!=0u)base=clamp(base*(1.0+detailWeight*(packedDetail.r-0.5)*0.85),0.0,1.0);
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissivePixelHlsl[] = R"BH(

struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; float3 normal : NORMAL; float2 uv : TEXCOORD0;  float2 receiverClipZW : TEXCOORD3; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
Texture2D emissiveTexture : register(t8);
SamplerState emissiveSampler : register(s8);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
Texture2D<float> pointShadowDepth:register(t14);
StructuredBuffer<uint> pointTable:register(t15);
float PointShadowVisibilityV1(float3 q,float3 planeNormal,uint pointOffset){
    float4 pointLightRadius=float4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    float4 pointProjection=float4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uint4 pointLayout=uint4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uint4 pointSlots0=uint4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uint4 pointSlots1=uint4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    float3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    float2 p;
    if(f==0u)p=float2(-q.z,q.y);else if(f==1u)p=float2(q.z,q.y);
    else if(f==2u)p=float2(q.x,-q.z);else if(f==3u)p=float2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=float2(-q.x,q.y);
    float2 uv=0.5+float2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    int2 local=clamp(int2(floor(uv*tile)),int2(0,0),int2(tile-1,tile-1));
    int2 base=int2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=pointShadowDepth.Load(int3(base+local,0))?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    float2 center=uv*tile-0.5;
    int2 origin=int2(floor(center));
    float2 t=frac(center);
    float2 gradient=float2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            float2 planeXY;
            if(f==0u)planeXY=float2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=float2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=float2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=float2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=float2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*float2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        int2 tap=clamp(origin+int2(x,y),int2(0,0),int2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,float2(tap)-center),-0.002,0.002)-pointProjection.z<=pointShadowDepth.Load(int3(base+tap,0))?1.0:0.0);
    }
    return visibility;
}
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base,float3 gn){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        float3 relative=-delta.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        float3 planeNormal=gn.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        float3 gn=cross(ddx(pos),ddy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 clipParams;uint4 tableLayout;float4 lightRight;float4 lightUp;float4 lightDepth;float4 levels[4];uint4 slots[16];float4 shadowProjection;float4 shadowViewport;float4 worldX;float4 worldY;float4 worldZ;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float2 xy=float2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(float4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    float2 sx=ddx(xy),sy=ddy(xy);
    float zx=ddx(z),zy=ddy(z),det=sx.x*sy.y-sx.y*sy.x;
    float3 normalDx=ddx(worldNormal),normalDy=ddy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    // Quad helper interpolation can collapse on a finite silhouette.
    // Pull same-primitive attributes at quarter-pixel offsets. Perspective
    // interpolation of clip z,w recovers the local device depth by ratio.
    if(abs(det)<=1.e-8||normalVariation<1.e-6){
        float3 nx=2.0*(EvaluateAttributeSnapped(worldNormal,int2(4,0))-EvaluateAttributeSnapped(worldNormal,int2(-4,0)));
        float3 ny=2.0*(EvaluateAttributeSnapped(worldNormal,int2(0,4))-EvaluateAttributeSnapped(worldNormal,int2(0,-4)));
        if(length(nx)+length(ny)>1.e-6){
            float2 xp=EvaluateAttributeSnapped(receiverClipZW,int2(4,0));
            float2 xm=EvaluateAttributeSnapped(receiverClipZW,int2(-4,0));
            float2 yp=EvaluateAttributeSnapped(receiverClipZW,int2(0,4));
            float2 ym=EvaluateAttributeSnapped(receiverClipZW,int2(0,-4));
            float4 w=float4(xp.y,xm.y,yp.y,ym.y);
            if(all(abs(w)>1.e-8)&&all(abs(w)<1.e20)){
                float4 depths=float4(xp.x,xm.x,yp.x,ym.x)/w;
                if(all(abs(depths+shadowProjection.z)>1.e-8)&&all(abs(depths)<1.e6)){
                    float3 cx=2.0*(receiverCoordinate(px+.25,py,depths.x)-receiverCoordinate(px-.25,py,depths.y));
                    float3 cy=2.0*(receiverCoordinate(px,py+.25,depths.z)-receiverCoordinate(px,py-.25,depths.w));
                    sx=float2(dot(cx,lightRight.xyz),dot(cx,lightUp.xyz));
            sy=float2(dot(cy,lightRight.xyz),dot(cy,lightUp.xyz));
            zx=dot(cx,lightDepth.xyz);zy=dot(cy,lightDepth.xyz);
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0,0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;

    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float2 normalSlope=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    float2 nsx=(-float2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    float2 nsy=(-float2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        float2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        float2 f=xy/size-page;
        float2 uv=float2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        int2 pixel=int2(floor(uv)),base=int2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        float2 slope=float2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            int2 t=clamp(pixel+int2(x,y),int2(0,0),int2(int(physical)-1,int(physical)-1));
            float2 tapOffset=float2(t)+float2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                float2 dq=float2(tapOffset.x,-tapOffset.y)*texel;
                float planeDepthDelta=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
            }
            float stored=sunShadow.Load(int3(base+t,0));
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                float2 delta=abs(float2(pixel+int2(x,y))+float2(.5,.5)-uv);
                float2 w=max(float2(0,0),float2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
float3 giLoad3(uint p){return float3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(float3 lo,float3 hi,float3 o,float3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
}
bool giTriHit(uint p,float3 o,float3 d,float mn,float mx,out float t){
    float3 a=giLoad3(p),e1=giLoad3(p+4u)-a,e2=giLoad3(p+8u)-a;
    float3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    float3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    float3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}


// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(float3 o,float3 d,float distance,inout uint nt,inout uint tt){
    uint n=0u;
    [loop] while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        [loop] for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
float3 giWorldRead(uint p){return float3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
float3 giWorldBounce(float px,float py,float depth,float3 normal,float3 geometricNormal,float3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return float3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uint3 dims=uint3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    float3 u=(world-origin)/spacing;
    float3 margin=float3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(u<float3(0,0,0))||any(u>float3(dims-uint3(1,1,1)));
    if(any(u< -margin)||any(u>float3(dims-uint3(1,1,1))+margin))return float3(0,0,0);
    u=clamp(u,float3(0,0,0),float3(dims-uint3(1,1,1)));
    uint3 cell=min(uint3(u),dims-uint3(2,2,2));
    float3 f=u-float3(cell);
    uint3 sub=min(uint3(f*8.0),uint3(7,7,7));
    uint3 subDims=(dims-uint3(1,1,1))*8u;
    uint3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    float3 rayOrigin=world+normalize(geometricNormal)*bias;
    float3 energy=float3(0,0,0);
    float coverage=0.0,unresolvedWeight=0.0;
    uint nt=0u,tt=0u;
    // Continuous tensor-product weights remove artificial tetrahedral planes.
    // All eight corners share the same face interpolation across grid cells.
    [loop] for(uint k=0u;k<8u;++k){
        uint3 corner=cell+uint3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float wx=(k&1u)!=0u?f.x:1.0-f.x;
        float wy=(k&2u)!=0u?f.y:1.0-f.y;
        float wz=(k&4u)!=0u?f.z:1.0-f.z;
        float w=wx*wy*wz;
        if(w<=0.0)continue;
        uint visibility=(cert>>(2u*k))&3u;
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            float3 delta=origin+spacing*float3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
            }
        }
        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
        for(uint a=0u;a<3u;++a){
            float nw=normal[a]*normal[a];
            if(nw>1e-8){
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                float3 lobe=giWorldRead(start+l);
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
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float2 uvDx=ddx(input.uv),uvDy=ddy(input.uv);
    bool useMip=(uint(roughnessEnvScale.w)&1u)!=0u;
    float3 n=normalize(input.normal);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;
    float3 v=normalize(viewDirection.xyz);
    if((uint(roughnessEnvScale.w)&4u)!=0u){
        float3 ray=float3((input.position.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-input.position.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-float3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=(useMip?albedoTexture.SampleGrad(albedoSampler,input.uv,uvDx,uvDy):albedoTexture.SampleLevel(albedoSampler,input.uv,0));
    float coverageAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5 &&
        coverageAlpha<alphaPolicy.y) discard;
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=(useMip?metallicRoughnessTexture.SampleGrad(metallicRoughnessSampler,input.uv,uvDx,uvDy):metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0));
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && nv>0.0 && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(input.position.x,input.position.y,input.position.z,n,(dot(n,input.normal)<0.0?-input.normal:input.normal),base,metal);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        if((uint(roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=environment.SampleLevel(environmentSampler,float3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                environment.SampleLevel(environmentSampler,float3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                environment.SampleLevel(environmentSampler,float3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(roughnessEnvScale.w)&16u)!=0u)incoming*=lerp(float3(.38,.32,.23),float3(1,1,1),saturate(n.y*.5+.5));
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
        if((uint(roughnessEnvScale.w)&128u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float mip=saturate(rough)*3.0;
            float3 reflected=reflect(-v,n);
            float3 rad=lerp(environment.SampleLevel(environmentSampler,reflected,floor(mip)).rgb,
                environment.SampleLevel(environmentSampler,reflected,ceil(mip)).rgb,frac(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(roughnessEnvScale.w)&32u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            float3 env=environment.SampleLevel(environmentSampler,n,0).rgb;
            float3 radiance=env*lerp(float3(.28,.23,.16),lerp(float3(.48,.77,1.25),float3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*roughnessEnvScale.y;
        }
    }
    if((uint(roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=saturate(input.color.r);
    float outputAlpha=alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+(emissiveFactor.xyz*(useMip?emissiveTexture.SampleGrad(emissiveSampler,input.uv,uvDx,uvDy):emissiveTexture.SampleLevel(emissiveSampler,input.uv,0)).rgb),outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissivePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissiveNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissiveCandidatesPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissiveCandidatesReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495739u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissivePenumbraPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldEmissivePenumbraNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && nv>0.0 && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrPixelHlsl[] = R"BH(

struct PixelInput {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tangent : TEXCOORD1;
    float tangentSign : TEXCOORD2;
 float2 receiverClipZW : TEXCOORD3; };
Texture2D albedoTexture : register(t3);
SamplerState albedoSampler : register(s3);
Texture2D metallicRoughnessTexture : register(t4);
SamplerState metallicRoughnessSampler : register(s4);
cbuffer TexturedPbrParams : register(b5) {
    float4 baseFactorMetallic;
    float4 roughnessEnvScale;
    float4 directionIntensity;
    float4 lightRgb;
    float4 viewDirection;
    float4 emissiveFactor;
    float4 alphaPolicy;
};
cbuffer SceneLightingV1 : register(b9) {
    float4 sceneDirection;
    float4 sceneColorAndLux;
    float4 sceneAmbientRadiance;
    float4 sceneLightingParameters;
};
Texture2D normalTexture : register(t6);
SamplerState normalSampler : register(s6);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
Texture2D emissiveTexture : register(t8);
SamplerState emissiveSampler : register(s8);

StructuredBuffer<uint> lights : register(t10);
StructuredBuffer<uint> grid : register(t11);
#define F(x) asfloat(x)
Texture2D<float> pointShadowDepth:register(t14);
StructuredBuffer<uint> pointTable:register(t15);
float PointShadowVisibilityV1(float3 q,float3 planeNormal,uint pointOffset){
    float4 pointLightRadius=float4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    float4 pointProjection=float4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uint4 pointLayout=uint4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uint4 pointSlots0=uint4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uint4 pointSlots1=uint4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    float3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    float2 p;
    if(f==0u)p=float2(-q.z,q.y);else if(f==1u)p=float2(q.z,q.y);
    else if(f==2u)p=float2(q.x,-q.z);else if(f==3u)p=float2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=float2(-q.x,q.y);
    float2 uv=0.5+float2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    int2 local=clamp(int2(floor(uv*tile)),int2(0,0),int2(tile-1,tile-1));
    int2 base=int2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=pointShadowDepth.Load(int3(base+local,0))?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    float2 center=uv*tile-0.5;
    int2 origin=int2(floor(center));
    float2 t=frac(center);
    float2 gradient=float2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            float2 planeXY;
            if(f==0u)planeXY=float2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=float2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=float2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=float2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=float2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*float2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        int2 tap=clamp(origin+int2(x,y),int2(0,0),int2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,float2(tap)-center),-0.002,0.002)-pointProjection.z<=pointShadowDepth.Load(int3(base+tap,0))?1.0:0.0);
    }
    return visibility;
}
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base,float3 gn){
    uint i=index*16;
    float3 delta=float3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    float3 color=float3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(color==float3(0.0,0.0,0.0)))return float3(0.0,0.0,0.0);
    float3 l=delta*rsqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        float3 axis=float3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return float3(0.0,0.0,0.0);
    float3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return float3(0.0,0.0,0.0);
    h*=rsqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    float3 f0=0.04*(1.0-metal)+base*metal;
    float3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    float3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    float3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        float3 relative=-delta.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        float3 planeNormal=gn.x*float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
float3 localRadiance(float px,float py,float deviceDepth,float3 worldNormal,float rough,float metal,float3 base){
    if(grid[1]==0u)return float3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    float3 pos=float3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    float3 n=normalize(float3(dot(worldNormal,float3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,float3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,float3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        float3 gn=cross(ddx(pos),ddy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    float3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    float3 sum=float3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 clipParams;uint4 tableLayout;float4 lightRight;float4 lightUp;float4 lightDepth;float4 levels[4];uint4 slots[16];float4 shadowProjection;float4 shadowViewport;float4 worldX;float4 worldY;float4 worldZ;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float2 xy=float2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(float4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    float2 sx=ddx(xy),sy=ddy(xy);
    float zx=ddx(z),zy=ddy(z),det=sx.x*sy.y-sx.y*sy.x;
    float3 normalDx=ddx(worldNormal),normalDy=ddy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    // Quad helper interpolation can collapse on a finite silhouette.
    // Pull same-primitive attributes at quarter-pixel offsets. Perspective
    // interpolation of clip z,w recovers the local device depth by ratio.
    if(abs(det)<=1.e-8||normalVariation<1.e-6){
        float3 nx=2.0*(EvaluateAttributeSnapped(worldNormal,int2(4,0))-EvaluateAttributeSnapped(worldNormal,int2(-4,0)));
        float3 ny=2.0*(EvaluateAttributeSnapped(worldNormal,int2(0,4))-EvaluateAttributeSnapped(worldNormal,int2(0,-4)));
        if(length(nx)+length(ny)>1.e-6){
            float2 xp=EvaluateAttributeSnapped(receiverClipZW,int2(4,0));
            float2 xm=EvaluateAttributeSnapped(receiverClipZW,int2(-4,0));
            float2 yp=EvaluateAttributeSnapped(receiverClipZW,int2(0,4));
            float2 ym=EvaluateAttributeSnapped(receiverClipZW,int2(0,-4));
            float4 w=float4(xp.y,xm.y,yp.y,ym.y);
            if(all(abs(w)>1.e-8)&&all(abs(w)<1.e20)){
                float4 depths=float4(xp.x,xm.x,yp.x,ym.x)/w;
                if(all(abs(depths+shadowProjection.z)>1.e-8)&&all(abs(depths)<1.e6)){
                    float3 cx=2.0*(receiverCoordinate(px+.25,py,depths.x)-receiverCoordinate(px-.25,py,depths.y));
                    float3 cy=2.0*(receiverCoordinate(px,py+.25,depths.z)-receiverCoordinate(px,py-.25,depths.w));
                    sx=float2(dot(cx,lightRight.xyz),dot(cx,lightUp.xyz));
            sy=float2(dot(cy,lightRight.xyz),dot(cy,lightUp.xyz));
            zx=dot(cx,lightDepth.xyz);zy=dot(cy,lightDepth.xyz);
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0,0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;

    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float2 normalSlope=-float2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    float2 nsx=(-float2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    float2 nsy=(-float2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        float2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        float2 f=xy/size-page;
        float2 uv=float2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        int2 pixel=int2(floor(uv)),base=int2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        float2 slope=float2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            int2 t=clamp(pixel+int2(x,y),int2(0,0),int2(int(physical)-1,int(physical)-1));
            float2 tapOffset=float2(t)+float2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                float2 dq=float2(tapOffset.x,-tapOffset.y)*texel;
                float planeDepthDelta=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
            }
            float stored=sunShadow.Load(int3(base+t,0));
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                float2 delta=abs(float2(pixel+int2(x,y))+float2(.5,.5)-uv);
                float2 w=max(float2(0,0),float2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
float3 giLoad3(uint p){return float3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(float3 lo,float3 hi,float3 o,float3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
}
bool giTriHit(uint p,float3 o,float3 d,float mn,float mx,out float t){
    float3 a=giLoad3(p),e1=giLoad3(p+4u)-a,e2=giLoad3(p+8u)-a;
    float3 v=cross(d,e2);float det=dot(e1,v);
    if(abs(det)<=1.e-7*sqrt(dot(e1,e1)*dot(e2,e2)*dot(d,d)))return false;
    float3 s=o-a;float u=dot(s,v)/det;if(u< -8.e-6||u>1.0+8.e-6)return false;
    float3 q=cross(s,e1);float w=dot(d,q)/det;if(w< -8.e-6||u+w>1.0+8.e-6)return false;
    t=dot(e2,q)/det;return t>=mn&&t<=mx;
}


// 0 clear, 1 blocked, 2 budget exhausted. Never treat failure as visibility.
uint giSegment(float3 o,float3 d,float distance,inout uint nt,inout uint tt){
    uint n=0u;
    [loop] while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        [loop] for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
float3 giWorldRead(uint p){return float3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
float3 giWorldBounce(float px,float py,float depth,float3 normal,float3 geometricNormal,float3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return float3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    float3 world=float3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    float3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uint3 dims=uint3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    float3 u=(world-origin)/spacing;
    float3 margin=float3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(u<float3(0,0,0))||any(u>float3(dims-uint3(1,1,1)));
    if(any(u< -margin)||any(u>float3(dims-uint3(1,1,1))+margin))return float3(0,0,0);
    u=clamp(u,float3(0,0,0),float3(dims-uint3(1,1,1)));
    uint3 cell=min(uint3(u),dims-uint3(2,2,2));
    float3 f=u-float3(cell);
    uint3 sub=min(uint3(f*8.0),uint3(7,7,7));
    uint3 subDims=(dims-uint3(1,1,1))*8u;
    uint3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    float3 rayOrigin=world+normalize(geometricNormal)*bias;
    float3 energy=float3(0,0,0);
    float coverage=0.0,unresolvedWeight=0.0;
    uint nt=0u,tt=0u;
    // Continuous tensor-product weights remove artificial tetrahedral planes.
    // All eight corners share the same face interpolation across grid cells.
    [loop] for(uint k=0u;k<8u;++k){
        uint3 corner=cell+uint3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float wx=(k&1u)!=0u?f.x:1.0-f.x;
        float wy=(k&2u)!=0u?f.y:1.0-f.y;
        float wz=(k&4u)!=0u?f.z:1.0-f.z;
        float w=wx*wy*wz;
        if(w<=0.0)continue;
        uint visibility=(cert>>(2u*k))&3u;
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            float3 delta=origin+spacing*float3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
                if(state==2u){unresolvedWeight+=w;continue;}
                if(state==1u)continue;
            }
        }
        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;
        for(uint a=0u;a<3u;++a){
            float nw=normal[a]*normal[a];
            if(nw>1e-8){
                uint l=(probe*6u+a*2u+(normal[a]<0.0?1u:0u))*16u;
                float3 lobe=giWorldRead(start+l);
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
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float2 uvDx=ddx(input.uv),uvDy=ddy(input.uv);
    bool useMip=(uint(roughnessEnvScale.w)&1u)!=0u;
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=(useMip?normalTexture.SampleGrad(normalSampler,input.uv,uvDx,uvDy):normalTexture.SampleLevel(normalSampler,input.uv,0)).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    if((uint(roughnessEnvScale.w)&4u)!=0u){
        float3 ray=float3((input.position.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-input.position.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-float3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=(useMip?albedoTexture.SampleGrad(albedoSampler,input.uv,uvDx,uvDy):albedoTexture.SampleLevel(albedoSampler,input.uv,0));
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=(useMip?metallicRoughnessTexture.SampleGrad(metallicRoughnessSampler,input.uv,uvDx,uvDy):metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0));
    float metal=saturate(baseFactorMetallic.w*mr.b);
    float rough=max(0.045,saturate(roughnessEnvScale.x*mr.g));
    float nl=saturate(dot(n,l)), nv=saturate(dot(n,v));
    float3 directRadiance=float3(0,0,0);
    if (nl>0.0 && (nv>0.0 || (frontFace && alphaPolicy.z<0.5 && (uint(roughnessEnvScale.w)&4u)!=0u)) && sceneLightingParameters.x>0.5 && sceneColorAndLux.w>0.0) {
        float3 halfVec=normalize(l+v);
        float nh=saturate(dot(n,halfVec));
        float vh=saturate(dot(v,halfVec));
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        float3 F0=0.04*(1.0-metal)+base*metal;
        float3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);
        float3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        float3 diffuse=(1.0-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneColorAndLux.xyz*sceneColorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(input.position.x,input.position.y,input.position.z,n,(dot(n,input.normal)<0.0?-input.normal:input.normal),base,metal);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        if((uint(roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=environment.SampleLevel(environmentSampler,float3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                environment.SampleLevel(environmentSampler,float3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                environment.SampleLevel(environmentSampler,float3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(roughnessEnvScale.w)&16u)!=0u)incoming*=lerp(float3(.38,.32,.23),float3(1,1,1),saturate(n.y*.5+.5));
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
        if((uint(roughnessEnvScale.w)&128u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float mip=saturate(rough)*3.0;
            float3 reflected=reflect(-v,n);
            float3 rad=lerp(environment.SampleLevel(environmentSampler,reflected,floor(mip)).rgb,
                environment.SampleLevel(environmentSampler,reflected,ceil(mip)).rgb,frac(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(roughnessEnvScale.w)&32u)!=0u) {
            float nv=saturate(dot(n,v));
            float3 f0=lerp(float3(.04,.04,.04),base,metal);
            float3 f=f0+(max(float3(1-rough,1-rough,1-rough),f0)-f0)*pow(1-nv,5);
            float3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            float3 env=environment.SampleLevel(environmentSampler,n,0).rgb;
            float3 radiance=env*lerp(float3(.28,.23,.16),lerp(float3(.48,.77,1.25),float3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*roughnessEnvScale.y;
        }
    }
    if((uint(roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=saturate(input.color.r);
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+(emissiveFactor.xyz*(useMip?emissiveTexture.SampleGrad(emissiveSampler,input.uv,uvDx,uvDy):emissiveTexture.SampleLevel(emissiveSampler,input.uv,0)).rgb),outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrCandidatesPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrCandidatesReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}

uint giCachedSegment(vec3 o,vec3 d,float distance,uint cellRay,uint maskStart,uint maskCount,inout uint nt,inout uint tt){
    uint table=maskStart+maskCount,entry=table+cellRay*2u;
    uint offset=pointTable[entry],count=pointTable[entry+1u];
    if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);
    uint data=table+maskCount*16u+offset;
    for(uint i=0u;i<count;++i){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+pointTable[data+i]*12u;
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance))continue;
        uint c=pointTable[160u+a+7u];
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u||fieldMagic==0x47495738u||fieldMagic==0x47495739u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giCachedSegment(rayOrigin,delta/dist,dist,((si.z*subDims.y+si.y)*subDims.x+si.x)*8u+k,start+96u*pointTable[149u],subDims.x*subDims.y*subDims.z,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495739u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrPenumbraPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

vec3 giRgb8(uint packed){return vec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u)/255.0;}
// Reciprocal direction calculated once per reflected ray. Exact zero
// components are handled separately to avoid 0*infinity at slab boundaries.
bool giReflectionBox(vec3 lo,vec3 hi,vec3 o,vec3 invD,bvec3 parallel,float mx){
    if((parallel.x&&(o.x<lo.x||o.x>hi.x))||(parallel.y&&(o.y<lo.y||o.y>hi.y))||(parallel.z&&(o.z<lo.z||o.z>hi.z)))return false;
    vec3 t0=(lo-o)*invD,t1=(hi-o)*invD;
    vec3 nearT=mix(min(t0,t1),vec3(-1.e30),parallel);
    vec3 farT=mix(max(t0,t1),vec3(1.e30),parallel);
    return max(.002,max(nearT.x,max(nearT.y,nearT.z)))<=min(mx,min(farT.x,min(farT.y,farT.z)));
}
vec3 giLocalReflection(float px,float py,float depth,vec3 gn,vec3 v,vec3 dir,float rough,vec3 fallback){
    if(pointTable[144u]!=0x47495737u||rough>=0.55)return fallback;
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
                (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    if(any(lessThan(u,vec3(-0.02)))||any(greaterThan(u,vec3(dims-uvec3(1))+0.02)))return fallback;
    gn=normalize(gn);
    if(dot(v,gn)<0.0)gn=-gn;
    if(dot(dir,gn)<=0.0)return fallback;
    vec3 o=world+gn*max(F(pointTable[155u]),0.002);
    bvec3 parallel=equal(dir,vec3(0));
    vec3 invD=1.0/mix(dir,vec3(1),parallel);
    // Extremely small nonzero components can overflow reciprocals: use
    // the original scalar slab path for those unusual rays.
    bool reciprocalSafe=!any(isinf(invD))&&!any(isnan(invD));
    float best=20.0;uint hit=0u,n=0u,nt=0u,tt=0u;
    while(n<pointTable[160u]){
        if(nt++>=min(pointTable[150u],2048u))return fallback;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!(reciprocalSafe?giReflectionBox(giLoad3(a),giLoad3(a+4u),o,invD,parallel,best):giBoxHit(giLoad3(a),giLoad3(a+4u),o,dir,0.002,best))){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt++>=min(pointTable[151u],2048u))return fallback;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;float t=0.0;
            if(giTriHit(b,o,dir,0.002,best,t)&&t<best){best=t;hit=b;}
        }
        n=escape;
    }
    if(hit==0u)return fallback;
    vec3 hp=o+dir*best;
    vec3 hn=normalize(cross(giLoad3(hit+4u)-giLoad3(hit),giLoad3(hit+8u)-giLoad3(hit)));
    if(dot(hn,dir)>0.0)hn=-hn;
    vec3 albedo=giRgb8(pointTable[160u+hit+7u]);
    vec3 emission=giRgb8(pointTable[160u+hit+11u]);
    // Coarse hit shading: interpolate the existing incident irradiance.
    // This is a radiance approximation, not a fully textured secondary hit.
    vec3 q=clamp((hp-origin)/spacing,vec3(0),vec3(dims-uvec3(1)));
    uvec3 cell=min(uvec3(q),dims-uvec3(2));vec3 f=q-vec3(cell),irr=vec3(0);
    uint start=144u+pointTable[148u];
    for(uint k=0u;k<8u;++k){
        uvec3 c=cell+uvec3(k&1u,(k>>1u)&1u,(k>>2u)&1u);
        float w=((k&1u)!=0u?f.x:1.0-f.x)*((k&2u)!=0u?f.y:1.0-f.y)*((k&4u)!=0u?f.z:1.0-f.z);
        uint probe=(c.z*dims.y+c.y)*dims.x+c.x;
        for(uint a=0u;a<3u;++a)irr+=giWorldRead(start+(probe*6u+a*2u+(hn[a]<0.0?1u:0u))*16u)*(w*hn[a]*hn[a]);
    }
    vec3 rad=emission+albedo*irr/3.14159265358979323846;
    // Use existing shadowed local-light evaluation in camera space.
    uint camera=grid[0];
    if(grid[1]>0u){
        vec3 right=vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]));
        vec3 up=vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]));
        vec3 forward=vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 rel=hp-vec3(worldX.w,worldY.w,worldZ.w);
        vec3 cp=vec3(dot(rel,right),dot(rel,up),dot(rel,forward));
        vec3 cn=vec3(dot(hn,right),dot(hn,up),dot(hn,forward));
        vec3 cv=-vec3(dot(dir,right),dot(dir,up),dot(dir,forward));
        for(uint i=0u;i<min(grid[1],16u);++i)rad+=lightValue(i,cp,cn,cv,0.9,0.0,albedo,cn);
    }
    return mix(max(rad,vec3(0)),fallback,smoothstep(0.20,0.55,rough));
}
void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            rad=giLocalReflection(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal,v,reflected,rough,rad);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kGiWorldPbrPenumbraNoReflectionPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=1) in vec3 fragNormal;
layout(location=2) in vec2 fragUv;
layout(location=3) in vec3 fragTangent;
layout(location=4) in float fragTangentSign;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(set=0,binding=4) uniform sampler2D metallicRoughnessTexture;
layout(set=0,binding=5,std140) uniform TexturedPbrParams {
    vec4 baseFactorMetallic;
    vec4 roughnessEnvScale;
    vec4 directionIntensity;
    vec4 lightRgb;
    vec4 viewDirection;
    vec4 emissiveFactor;
    vec4 alphaPolicy;
} params;
layout(set=0,binding=9,std140) uniform SceneLightingV1 {
    vec4 directionToLight;
    vec4 colorAndLux;
    vec4 ambientRadiance;
    vec4 parameters;
} sceneLighting;
layout(set=0,binding=6) uniform sampler2D normalTexture;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=8) uniform sampler2D emissiveTexture;
layout(std430,set=0,binding=10) readonly buffer Lights {uint lights[];};
layout(std430,set=0,binding=11) readonly buffer Grid {uint grid[];};
#define F(x) uintBitsToFloat(x)
layout(set=0,binding=14) uniform sampler2D pointShadowDepth;
layout(std430,set=0,binding=15) readonly buffer PointShadowLive {uint pointTable[];};
float PointShadowVisibilityV1(vec3 q,vec3 planeNormal,uint pointOffset){
    vec4 pointLightRadius=vec4(F(pointTable[pointOffset+0u]),F(pointTable[pointOffset+1u]),F(pointTable[pointOffset+2u]),F(pointTable[pointOffset+3u]));
    vec4 pointProjection=vec4(F(pointTable[pointOffset+4u]),F(pointTable[pointOffset+5u]),F(pointTable[pointOffset+6u]),F(pointTable[pointOffset+7u]));
    uvec4 pointLayout=uvec4(pointTable[pointOffset+8u],pointTable[pointOffset+9u],pointTable[pointOffset+10u],pointTable[pointOffset+11u]);
    uvec4 pointSlots0=uvec4(pointTable[pointOffset+12u],pointTable[pointOffset+13u],pointTable[pointOffset+14u],pointTable[pointOffset+15u]);
    uvec4 pointSlots1=uvec4(pointTable[pointOffset+16u],pointTable[pointOffset+17u],pointTable[pointOffset+18u],pointTable[pointOffset+19u]);

    vec3 a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<pointProjection.x||dot(q,q)>pointLightRadius.w*pointLightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?pointSlots0[f]:pointSlots1[f-4u];
    if(slot>=pointLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*pointProjection.y);
    int tile=int(pointLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%pointLayout.y,slot/pointLayout.y)*tile;
    float depth=pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*(1.0-pointProjection.x/z);
    if(pointProjection.w<0.5)return depth-pointProjection.z<=texelFetch(pointShadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    vec2 gradient=vec2(0.0,0.0);
    if(pointProjection.w>1.5){
        float planeDistance=dot(planeNormal,q);
        if(abs(planeDistance)>1.e-4*max(length(q),1.e-4)){
            vec2 planeXY;
            if(f==0u)planeXY=vec2(-planeNormal.z,planeNormal.y);else if(f==1u)planeXY=vec2(planeNormal.z,planeNormal.y);
            else if(f==2u)planeXY=vec2(planeNormal.x,-planeNormal.z);else if(f==3u)planeXY=vec2(planeNormal.x,planeNormal.z);
            else if(f==4u)planeXY=planeNormal.xy;else planeXY=vec2(-planeNormal.x,planeNormal.y);
            gradient=-pointLightRadius.w/(pointLightRadius.w-pointProjection.x)*pointProjection.x*2.0*pointProjection.y*vec2(planeXY.x,-planeXY.y)/(planeDistance*float(tile));
        }
    }
    // Optional bounded PCSS-like contact hardening. The attenuation radius
    // is not the emitter radius: the latter is an explicit metric input.
    if(pointProjection.w>2.0){
        float emitter=pointProjection.w-2.0;
        float projectionScale=float(tile)/(2.0*z*pointProjection.y);
        float search=clamp(emitter*projectionScale,1.0,3.0);
        // Keep the entire footprint inside its cube face. Existing PCF
        // handles boundary pixels until cross-face sampling is implemented.
        if(all(greaterThanEqual(center,vec2(4)))&&all(lessThanEqual(center,vec2(tile-5)))){
            float sumBlocker=0.0,countBlocker=0.0;
            float A=pointLightRadius.w/(pointLightRadius.w-pointProjection.x);
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                ivec2 tap=ivec2(floor(center+vec2(x,y)*search+0.5));
                float stored=texelFetch(pointShadowDepth,base+tap,0).r;
                float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                if(stored<1.0&&stored<receiver){
                    float blocker=pointProjection.x/max(1.0-stored/A,1.e-7);
                    sumBlocker+=clamp(blocker,pointProjection.x,z);countBlocker+=1.0;
                }
            }
            if(countBlocker>0.0){
                float blocker=sumBlocker/countBlocker;
                float penumbra=clamp(emitter*max(z-blocker,0.0)/max(blocker,pointProjection.x)*projectionScale,0.0,3.0);
                if(penumbra>0.75){
                    // Nine bilinear PCF samples at fractional offsets. Each
                    // tap uses a plane-corrected receiver depth.
                    float softened=0.0,total=0.0;
                    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
                        vec2 cp=center+vec2(i,j)*penumbra;
                        ivec2 lo=ivec2(floor(cp));vec2 w=fract(cp);
                        float kernel=float((2-abs(i))*(2-abs(j)));
                        for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                            ivec2 tap=lo+ivec2(x,y);
                            float bw=(x==0?1.0-w.x:w.x)*(y==0?1.0-w.y:w.y)*kernel;
                            float receiver=depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z;
                            softened+=bw*(receiver<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);total+=bw;
                        }
                    }
                    // Blend smoothly to the original center PCF.
                    float original=0.0;
                    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
                        ivec2 tap=origin+ivec2(x,y);
                        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
                        original+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
                    }
                    return mix(original,softened/max(total,1.e-6),smoothstep(.75,1.5,penumbra));
                }
            }
        }
    }
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth+clamp(dot(gradient,vec2(tap)-center),-0.002,0.002)-pointProjection.z<=texelFetch(pointShadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base,vec3 gn){
    uint i=index*16;
    vec3 delta=vec3(F(lights[i]),F(lights[i+1]),F(lights[i+2]))-p;
    float radius=F(lights[i+3]);
    vec3 color=vec3(F(lights[i+4]),F(lights[i+5]),F(lights[i+6]));
    float intensity=F(lights[i+7]);
    float d2=dot(delta,delta),r2=radius*radius;
    if(d2<=0.0||d2>=r2||intensity<=0.0||all(equal(color,vec3(0.0,0.0,0.0))))return vec3(0.0,0.0,0.0);
    vec3 l=delta*inversesqrt(d2);
    float q=d2/r2,window=1.0-q*q;
    float attenuation=window*window/max(d2,0.0001);
    if(lights[i+12]!=0u){
        vec3 axis=vec3(F(lights[i+8]),F(lights[i+9]),F(lights[i+10]));
        float outer=F(lights[i+11]),inner=F(lights[i+13]);
        float t=clamp((dot(-l,axis)-outer)/(inner-outer),0.0,1.0);
        attenuation*=t*t*(3.0-2.0*t);
    }
    float lux=attenuation*intensity;
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0);
    if(nl<=0.0||nv<=0.0||lux<=0.0)return vec3(0.0,0.0,0.0);
    vec3 h=l+v;
    float h2=dot(h,h);
    if(h2<=1.e-7)return vec3(0.0,0.0,0.0);
    h*=inversesqrt(h2);
    float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float a=rough*rough,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.14159265358979323846*denom*denom);
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));
    vec3 f0=0.04*(1.0-metal)+base*metal;
    vec3 fresnel=f0+(1.0-f0)*pow(max(1.0-vh,0.0),5.0);
    vec3 specular=D*G*fresnel/(4.0*nl*nv+1.e-7);
    vec3 diffuse=(1.0-fresnel)*(1.0-metal)*base/3.14159265358979323846;
    uint pointOffset=0xffffffffu;
    if(index<64u)pointOffset=pointTable[80u+index];
    if(pointOffset<80u){
        uint camera=grid[0];
        vec3 relative=-delta.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            -delta.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            -delta.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        vec3 planeNormal=gn.x*vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))
            +gn.y*vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))
            +gn.z*vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12]));
        lux*=PointShadowVisibilityV1(relative,planeNormal,pointOffset);
    }
    return (diffuse+specular)*color*lux*nl;
}
uint locateAxis(float p,uint start,uint count){
    if(p<F(grid[start])||p>F(grid[start+count]))return 0xffffffffu;
    uint lo=0u,hi=count;
    while(hi-lo>1u){
        uint m=(lo+hi)/2u;
        if(p<F(grid[start+m]))hi=m;else lo=m;
    }
    return lo;
}
vec3 localRadiance(float px,float py,float deviceDepth,vec3 worldNormal,float rough,float metal,vec3 base){
    if(grid[1]==0u)return vec3(0.0,0.0,0.0);
    uint camera=grid[0];
    float depth=F(grid[camera+14])/(deviceDepth+F(grid[camera+13]));
    vec3 pos=vec3((px*F(grid[camera])-1.0)*depth*F(grid[camera+2]),
        (1.0-py*F(grid[camera+1]))*depth*F(grid[camera+3]),depth);
    vec3 n=normalize(vec3(dot(worldNormal,vec3(F(grid[camera+4]),F(grid[camera+5]),F(grid[camera+6]))),
        dot(worldNormal,vec3(F(grid[camera+7]),F(grid[camera+8]),F(grid[camera+9]))),
        dot(worldNormal,vec3(F(grid[camera+10]),F(grid[camera+11]),F(grid[camera+12])))));
        vec3 gn=cross(dFdx(pos),dFdy(pos));
    float gn2=dot(gn,gn);
    gn=gn2>1.e-24?gn/sqrt(max(gn2,1.e-24)):n;
    vec3 v=normalize(-pos);
    uint nx=grid[2],ny=grid[3],nz=grid[4],words=grid[5];
    uint x=0xffffffffu,y=x,z=x;
    if(pos.z>0.0){
        x=locateAxis(pos.x/pos.z,8u,nx);
        y=locateAxis(pos.y/pos.z,9u+nx,ny);
        z=locateAxis(pos.z,10u+nx+ny,nz);
    }
    vec3 sum=vec3(0.0,0.0,0.0);
    uint evaluated=0u;
    if(grid[6]==0u||x>=nx||y>=ny||z>=nz){
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base,gn);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base,gn);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 clipParams;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];vec4 shadowProjection;vec4 shadowViewport;vec4 worldX;vec4 worldY;vec4 worldZ;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(clipParams.x<0.5)return 1.0;
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
    float z=dot(vec4(world,1.0),lightDepth);
    // Derivatives in common light-space metres, before divergent page lookup.
    vec2 sx=dFdx(xy),sy=dFdy(xy);
    float zx=dFdx(z),zy=dFdy(z),det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0,0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Depth reconstruction can amplify quantization in small derivative
    // quads. For a constant authored normal, use its analytic plane slope.
    // On varying normals keep the geometric derivative except on collapse.
    float depthNorm2=dot(lightDepth.xyz,lightDepth.xyz);
    float nz=dot(worldNormal,lightDepth.xyz)/depthNorm2;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    if(abs(nz)>1.e-8&&(abs(det)<=1.e-8||((uint(params.roughnessEnvScale.w)&8u)==0u&&(dot(grad,grad)<1.e-14||normalVariation<1.e-6))))
        grad=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/nz;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    vec2 normalSlope=-vec2(dot(worldNormal,lightRight.xyz),dot(worldNormal,lightUp.xyz))/safeNz;
    // The raw interpolated normal is affine on the receiver triangle.
    // Differentiate the projected slope with the quotient rule at this
    // lane instead of differencing its nonlinear ratio across the quad.
    // This avoids a large curvature error when the light becomes grazing.
    float nzDx=dot(normalDx,lightDepth.xyz)/depthNorm2;
    float nzDy=dot(normalDy,lightDepth.xyz)/depthNorm2;
    vec2 nsx=(-vec2(dot(normalDx,lightRight.xyz),dot(normalDx,lightUp.xyz))
        -normalSlope*nzDx)/safeNz;
    vec2 nsy=(-vec2(dot(normalDy,lightRight.xyz),dot(normalDy,lightUp.xyz))
        -normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    if(z<0.0||z>1.0)return 1.0;
    for(uint l=0u;l<tableLayout.x;++l){
        float texel=levels[l].z,size=texel*clipParams.z;
        vec2 page=floor(xy/size),local=page-levels[l].xy;
        if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
        uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x),slot=slots[index/4u][index%4u];
        if(slot>=tableLayout.w)continue;
        float physical=clipParams.z+2.0*clipParams.w;
        vec2 f=xy/size-page;
        vec2 uv=vec2(f.x,1.0-f.y)*clipParams.z+clipParams.w;
        ivec2 pixel=ivec2(floor(uv)),base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
        vec2 slope=vec2(grad.x,-grad.y)*texel;
        // Convert the selected backend's half-subpixel raster uncertainty
        // to local normalized depth, bounded at grazing/singular slopes.
        float rasterTolerance=min((abs(slope.x)+abs(slope.y))*max(shadowViewport.z,0.0),
                                  texel*length(lightDepth.xyz));
        bool tent=(uint(params.roughnessEnvScale.w)&2u)!=0u&&clipParams.w>=2.0&&clipParams.x>1.5;
        int radius=clipParams.x>1.5?(tent?2:1):0;
        float sum=0.0;
        bool continuous=tent&&(uint(params.roughnessEnvScale.w)&256u)!=0u;
        float totalWeight=0.0;
        bool anyBlockedTap=false;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 t=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
            vec2 tapOffset=vec2(t)+vec2(.5,.5)-uv;
            float receiverDepth=z+dot(slope,tapOffset);
            float confidence=1.0;
            if(curvatureValid){
                vec2 dq=vec2(tapOffset.x,-tapOffset.y)*texel;
                float linear=dot(grad,dq);
                float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                    -dot(abs(grad-normalSlope),abs(dq));
                float limit=texel*length(lightDepth.xyz);
                receiverDepth+=clamp(curved-linear,-limit,0.0);
                // Adapt the PCF footprint rather than allowing uncertain
                // extrapolation to add false occlusion. Nearest tap remains.
                // Fade over the last quarter of the one-texel depth budget.
                if(x!=0||y!=0)
                    confidence=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
            }
            float stored=texelFetch(sunShadow,base+t,0).r;
            float weight=tent?float((3-abs(x))*(3-abs(y))):1.0;
            if(continuous){
                vec2 delta=abs(vec2(pixel+ivec2(x,y))+vec2(.5,.5)-uv);
                vec2 w=max(vec2(0,0),vec2(2.5,2.5)-delta);
                weight=w.x*w.y;
            }
            bool adapt=curvatureValid&&radius>0;
            if(adapt)weight*=confidence;
            if(continuous||adapt)totalWeight+=weight;
            bool visible=stored>=1.0||receiverDepth-clipParams.y-rasterTolerance<=stored;
            if(visible)sum+=weight;
            else if(weight>0.0)anyBlockedTap=true;
        }
        // The entirely lit case must be exactly one, independent of
        // reciprocal approximation and the adaptive normalization.
        if(!anyBlockedTap)return 1.0;
        return sum/((continuous||(curvatureValid&&radius>0))?max(totalWeight,1.e-8):(tent?81.0:float((2*radius+1)*(2*radius+1))));
    }
    return 1.0;
}
vec3 giLoad3(uint p){return vec3(F(pointTable[160u+p]),F(pointTable[160u+p+1u]),F(pointTable[160u+p+2u]));}
bool giBoxHit(vec3 lo,vec3 hi,vec3 o,vec3 d,float mn,float mx){
    for(uint a=0u;a<3u;++a){
        if(d[a]==0.0){if(o[a]<lo[a]||o[a]>hi[a])return false;continue;}
        float t0=(lo[a]-o[a])/d[a],t1=(hi[a]-o[a])/d[a];
        mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1));if(mn>mx)return false;
    }
    return true;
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
    uint n=0u;
    while(n<pointTable[160u]){
        if(nt>=pointTable[150u])return 2u;
        ++nt;
        uint a=4u+n*12u,c=pointTable[160u+a+7u],escape=pointTable[160u+a+8u];
        if(!giBoxHit(giLoad3(a),giLoad3(a+4u),o,d,0.0,distance)){n=escape;continue;}
        if(c==0u){++n;continue;}
        for(uint j=0u;j<c;++j){
            if(tt>=pointTable[151u])return 2u;
            ++tt;
            uint b=pointTable[162u]+(pointTable[160u+a+3u]+j)*12u;
            float t=0.0;
            if(giTriHit(b,o,d,0.0,distance,t)&&t<distance)return 1u;
        }
        n=escape;
    }
    return 0u;
}
vec3 giWorldRead(uint p){return vec3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));}
vec3 giWorldBounce(float px,float py,float depth,vec3 normal,vec3 geometricNormal,vec3 base,float metal){
    if(metal>=0.999||dot(base,base)<=3e-12)return vec3(0,0,0);
    float d=shadowProjection.w/(depth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    vec3 world=vec3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    vec3 origin=giWorldRead(152u),spacing=giWorldRead(156u);
    uint packed=pointTable[159u];
    uvec3 dims=uvec3(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u);
    vec3 u=(world-origin)/spacing;
    vec3 margin=vec3(.03,.03,.03)/spacing;
    bool edgeReceiver=any(lessThan(u,vec3(0,0,0)))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))));
    if(any(lessThan(u,-margin))||any(greaterThan(u,vec3(dims-uvec3(1,1,1))+margin)))return vec3(0,0,0);
    u=clamp(u,vec3(0,0,0),vec3(dims-uvec3(1,1,1)));
    uvec3 cell=min(uvec3(u),dims-uvec3(2,2,2));
    vec3 f=u-vec3(cell);
    uvec3 sub=min(uvec3(f*8.0),uvec3(7,7,7));
    uvec3 subDims=(dims-uvec3(1,1,1))*8u;
    uvec3 si=cell*8u+sub;
    uint start=144u+pointTable[148u];
    uint fieldMagic=pointTable[144u];
    uint compactLobes=(fieldMagic==0x47495735u||fieldMagic==0x47495736u||fieldMagic==0x47495737u)?1u:0u;
    uint fastUnknown=fieldMagic==0x47495736u?1u:0u;
    uint cert=edgeReceiver?0u:pointTable[start+96u*pointTable[149u]+(si.z*subDims.y+si.y)*subDims.x+si.x];
    float bias=F(pointTable[155u]);
    vec3 rayOrigin=world+normalize(geometricNormal)*bias;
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
        if(visibility==2u)continue;
        if(visibility==0u&&fastUnknown==0u){
            vec3 delta=origin+spacing*vec3(corner)-rayOrigin;
            float dist=length(delta);
            if(dist>bias){
                uint state=giSegment(rayOrigin,delta/dist,dist,nt,tt);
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

void main() {
    vec2 uvDx=dFdx(fragUv),uvDy=dFdy(fragUv);
    bool useMip=(uint(params.roughnessEnvScale.w)&1u)!=0u;
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=(useMip?textureGrad(normalTexture,fragUv,uvDx,uvDy):textureLod(normalTexture,fragUv,0.0)).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    if((uint(params.roughnessEnvScale.w)&4u)!=0u){
        vec3 ray=vec3((gl_FragCoord.x*shadowViewport.x-1.0)*shadowProjection.x,
            (1.0-gl_FragCoord.y*shadowViewport.y)*shadowProjection.y,-1.0);
        v=normalize(-vec3(dot(ray,worldX.xyz),dot(ray,worldY.xyz),dot(ray,worldZ.xyz)));
    }
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=(useMip?textureGrad(albedoTexture,fragUv,uvDx,uvDy):textureLod(albedoTexture,fragUv,0.0));
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=(useMip?textureGrad(metallicRoughnessTexture,fragUv,uvDx,uvDy):textureLod(metallicRoughnessTexture,fragUv,0.0));
    float metal=clamp(params.baseFactorMetallic.w*mr.b,0.0,1.0);
    float rough=max(0.045,clamp(params.roughnessEnvScale.x*mr.g,0.0,1.0));
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),0.0);
    vec3 directRadiance=vec3(0.0);
    if (nl>0.0 && (nv>0.0 || (gl_FrontFacing && params.alphaPolicy.z<0.5 && (uint(params.roughnessEnvScale.w)&4u)!=0u)) && sceneLighting.parameters.x>0.5 && sceneLighting.colorAndLux.w>0.0) {
        vec3 halfVec=normalize(l+v);
        float nh=max(dot(n,halfVec),0.0), vh=max(dot(v,halfVec),0.0);
        float alpha=rough*rough, a2=alpha*alpha;
        float denom=nh*nh*(a2-1.0)+1.0;
        float D=a2/(3.14159265358979323846*denom*denom);
        float k=(rough+1.0)*(rough+1.0)/8.0;
        float g1l=nl/(nl*(1.0-k)+k), g1v=nv/(nv*(1.0-k)+k);
        vec3 F0=vec3(0.04)*(1.0-metal)+base*metal;
        vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-vh,5.0);
        vec3 spec=D*g1l*g1v*F/(4.0*nl*nv+0.0000001);
        vec3 diffuse=(vec3(1.0)-F)*(1.0-metal)*base/3.14159265358979323846;
        directRadiance=(diffuse+spec)*sceneLighting.colorAndLux.xyz*sceneLighting.colorAndLux.w*nl;
    }
    if(clipParams.x>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    directRadiance+=giWorldBounce(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,(dot(n,fragNormal)<0.0?-fragNormal:fragNormal),base,metal);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        if((uint(params.roughnessEnvScale.w)&64u)!=0u){
            float diffuseMip=(uint(params.roughnessEnvScale.w)&128u)!=0u?4.0:0.0;
            incoming=textureLod(environment,vec3(n.x>=0?1:-1,0,0),diffuseMip).rgb*n.x*n.x+
                textureLod(environment,vec3(0,n.y>=0?1:-1,0),diffuseMip).rgb*n.y*n.y+
                textureLod(environment,vec3(0,0,n.z>=0?1:-1),diffuseMip).rgb*n.z*n.z;
        }
        if((uint(params.roughnessEnvScale.w)&16u)!=0u)incoming*=mix(vec3(.38,.32,.23),vec3(1),clamp(n.y*.5+.5,0.0,1.0));
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
        if((uint(params.roughnessEnvScale.w)&128u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            float mip=clamp(rough,0.0,1.0)*3.0;
            vec3 reflected=reflect(-v,n);
            vec3 rad=mix(textureLod(environment,reflected,floor(mip)).rgb,
                textureLod(environment,reflected,ceil(mip)).rgb,fract(mip));
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+rad*f*params.roughnessEnvScale.y/(1+2*rough*rough);
        }
        if((uint(params.roughnessEnvScale.w)&32u)!=0u) {
            float nv=clamp(dot(n,v),0.0,1.0);
            vec3 f0=mix(vec3(.04),base,metal);
            vec3 f=f0+(max(vec3(1-rough),f0)-f0)*pow(1-nv,5);
            vec3 reflected=reflect(-v,n);
            float width=.035+.65*rough*rough;
            float sky=smoothstep(-width,width,reflected.y);
            float horizon=exp(-abs(reflected.y)/(width+.12));
            vec3 env=textureLod(environment,n,0.0).rgb;
            vec3 radiance=env*mix(vec3(.28,.23,.16),mix(vec3(.48,.77,1.25),vec3(1.55,1.38,1.10),horizon),sky);
            float visibility=1.0/(1.0+rough*rough*2.0);
            diagnosticEnvironment=diagnosticEnvironment*(1-f)+radiance*f*visibility*params.roughnessEnvScale.y;
        }
    }
    if((uint(params.roughnessEnvScale.w)&512u)!=0u)diagnosticEnvironment*=clamp(fragColor.r,0.0,1.0);
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*(useMip?textureGrad(emissiveTexture,fragUv,uvDx,uvDy):textureLod(emissiveTexture,fragUv,0.0)).rgb),
        outputAlpha);
}
)BH";
}
