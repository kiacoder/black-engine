#pragma once
namespace black::horizon::shaders {
inline constexpr char kShadowPageVertexHlsl[] = R"BH(
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
float4 VSMain(float3 position:POSITION):SV_POSITION {
    return mul(float4(position,1.0),worldViewProjection);
}
)BH";
inline constexpr char kShadowPageVertexGlsl[] = R"BH(#version 450
layout(push_constant) uniform Push {mat4 worldViewProjection;} pushConstants;
layout(location=0) in vec3 position;
void main(){
    gl_Position=pushConstants.worldViewProjection*vec4(position,1.0);
    gl_Position.y=-gl_Position.y;
}
)BH";
inline constexpr char kShadowPagePixelHlsl[] = R"BH(
float4 PSMain():SV_TARGET {return float4(0,0,0,1);}
)BH";
inline constexpr char kShadowPagePixelGlsl[] = R"BH(#version 450
layout(location=0) out vec4 outColor;
void main(){outColor=vec4(0,0,0,1);}
)BH";
// Depth-only cutout uses exactly the surface material's level-zero coverage.
inline constexpr char kShadowMaskVertexHlsl[] = R"BH(
cbuffer Transform : register(b0) { row_major float4x4 worldViewProjection; }
struct Output { float4 position:SV_POSITION; float2 uv:TEXCOORD0; };
Output VSMain(float3 position:POSITION,float2 uv:TEXCOORD0){
    Output o;o.position=mul(float4(position,1),worldViewProjection);o.uv=uv;return o;
}
)BH";
inline constexpr char kShadowMaskVertexGlsl[] = R"BH(#version 450
layout(push_constant) uniform Push {mat4 worldViewProjection;} pushConstants;
layout(location=0) in vec3 position;
layout(location=7) in vec2 uv;
layout(location=0) out vec2 maskUv;
void main(){gl_Position=pushConstants.worldViewProjection*vec4(position,1.0);gl_Position.y=-gl_Position.y;maskUv=uv;}
)BH";
inline constexpr char kShadowMaskPixelHlsl[] = R"BH(
Texture2D albedoTexture:register(t3);
SamplerState albedoSampler:register(s3);
cbuffer Material:register(b5) {
    float4 baseFactorMetallic,roughnessEnvScale,directionIntensity,lightRgb,viewDirection,emissiveFactor,alphaPolicy;
}
void PSMain(float4 position:SV_POSITION,float2 uv:TEXCOORD0){
    float coverage=saturate(albedoTexture.SampleLevel(albedoSampler,uv,0).a*alphaPolicy.x);
    if(coverage<alphaPolicy.y)discard;
}
)BH";
inline constexpr char kShadowMaskPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec2 maskUv;
layout(set=0,binding=3) uniform sampler2D albedoTexture;
layout(std140,set=0,binding=5) uniform Material {
    vec4 baseFactorMetallic,roughnessEnvScale,directionIntensity,lightRgb,viewDirection,emissiveFactor,alphaPolicy;
} params;
void main(){
    float coverage=clamp(textureLod(albedoTexture,maskUv,0.0).a*params.alphaPolicy.x,0.0,1.0);
    if(coverage<params.alphaPolicy.y)discard;
}
)BH";

// Receiver reference: explicit point comparisons, never interpolate depth
// before testing visibility. The 3x3 kernel fits within a two-texel guard.
inline constexpr char kShadowReceiverPixelHlsl[] = R"BH(
Texture2D<float> shadowDepth : register(t3);
cbuffer ShadowReceiver : register(b5) { float4 params; }
float4 PSMain(float4 position:SV_POSITION):SV_TARGET {
    float visibility=1.0;
    if(params.x>0.5){
        int2 pixel=int2(position.xy);
        int radius=params.x>1.5?1:0;
        float sum=0.0;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            int2 q=clamp(pixel+int2(x,y),int2(0,0),int2(int(params.z)-1,int(params.z)-1));
            sum+=(position.z-params.y<=shadowDepth.Load(int3(q,0)))?1.0:0.0;
        }
        visibility=sum/float((2*radius+1)*(2*radius+1));
    }
    return float4(float3(.125,.25,.5)+visibility*float3(2,1,.5),1);
}
)BH";
inline constexpr char kShadowReceiverPixelGlsl[] = R"BH(#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform ShadowReceiver {vec4 params;};
layout(location=0) out vec4 outColor;
void main(){
    float visibility=1.0;
    if(params.x>0.5){
        ivec2 pixel=ivec2(gl_FragCoord.xy);
        int radius=params.x>1.5?1:0;
        float sum=0.0;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 q=clamp(pixel+ivec2(x,y),ivec2(0),ivec2(int(params.z)-1));
            sum+=(gl_FragCoord.z-params.y<=texelFetch(shadowDepth,q,0).r)?1.0:0.0;
        }
        visibility=sum/float((2*radius+1)*(2*radius+1));
    }
    outColor=vec4(vec3(.125,.25,.5)+visibility*vec3(2,1,.5),1);
}
)BH";
inline constexpr char kSunShadowTexturedPixelHlsl[] = R"BH(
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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 shadowProjection;float4 shadowViewport;float4 shadowX;float4 shadowY;float4 shadowZ;float4 shadowWorldX;float4 shadowWorldY;float4 shadowWorldZ;float4 shadowRasterParams;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    float3 clip=float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    float2 uv=float2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    float2 sx=ddx(uv),sy=ddy(uv);
    float zx=ddx(clip.z),zy=ddy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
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
                    sx=float2(cx.x,-cx.y)*(.5*shadowViewport.w);
            sy=float2(cy.x,-cy.y)*(.5*shadowViewport.w);
            zx=cx.z;zy=cy.z;
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0.0,0.0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    float2 normalSlope=float2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;

    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    float2 nsx=(float2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    float2 nsy=(float2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),float2(max(shadowRasterParams.x,0.0),max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    int2 q=int2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        int2 t=clamp(q+int2(x,y),int2(0,0),int2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        float2 dq=float2(t)+float2(.5,.5)-uv;
        float planeDepthDelta=dot(grad,dq);
        float receiverDepth=clip.z+planeDepthDelta;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
        }
        float storedDepth=sunShadow.Load(int3(t,0));
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;
    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float coverageAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5 &&
        coverageAlpha<alphaPolicy.y) discard;
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";
inline constexpr char kSunShadowTexturedPixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 shadowProjection;vec4 shadowViewport;vec4 shadowX;vec4 shadowY;vec4 shadowZ;vec4 shadowWorldX;vec4 shadowWorldY;vec4 shadowWorldZ;vec4 shadowRasterParams;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    vec3 clip=vec3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    vec2 uv=vec2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    vec2 sx=dFdx(uv),sy=dFdy(uv);
    float zx=dFdx(clip.z),zy=dFdy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0.0,0.0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    vec2 normalSlope=vec2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    vec2 nsx=(vec2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    vec2 nsy=(vec2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),vec2(max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    ivec2 q=ivec2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        ivec2 t=clamp(q+ivec2(x,y),ivec2(0,0),ivec2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        vec2 dq=vec2(t)+vec2(.5,.5)-uv;
        float linear=dot(grad,dq);
        float receiverDepth=clip.z+linear;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-linear,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
        }
        float storedDepth=texelFetch(sunShadow,t,0).r;
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
void main() {
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kSunShadowNormalPixelHlsl[] = R"BH(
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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 shadowProjection;float4 shadowViewport;float4 shadowX;float4 shadowY;float4 shadowZ;float4 shadowWorldX;float4 shadowWorldY;float4 shadowWorldZ;float4 shadowRasterParams;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    float3 clip=float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    float2 uv=float2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    float2 sx=ddx(uv),sy=ddy(uv);
    float zx=ddx(clip.z),zy=ddy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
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
                    sx=float2(cx.x,-cx.y)*(.5*shadowViewport.w);
            sy=float2(cy.x,-cy.y)*(.5*shadowViewport.w);
            zx=cx.z;zy=cy.z;
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0.0,0.0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    float2 normalSlope=float2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;

    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    float2 nsx=(float2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    float2 nsy=(float2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),float2(max(shadowRasterParams.x,0.0),max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    int2 q=int2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        int2 t=clamp(q+int2(x,y),int2(0,0),int2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        float2 dq=float2(t)+float2(.5,.5)-uv;
        float planeDepthDelta=dot(grad,dq);
        float receiverDepth=clip.z+planeDepthDelta;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
        }
        float storedDepth=sunShadow.Load(int3(t,0));
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=normalTexture.SampleLevel(normalSampler,input.uv,0).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+emissiveFactor.xyz,outputAlpha);
}
)BH";
inline constexpr char kSunShadowNormalPixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 shadowProjection;vec4 shadowViewport;vec4 shadowX;vec4 shadowY;vec4 shadowZ;vec4 shadowWorldX;vec4 shadowWorldY;vec4 shadowWorldZ;vec4 shadowRasterParams;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    vec3 clip=vec3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    vec2 uv=vec2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    vec2 sx=dFdx(uv),sy=dFdy(uv);
    float zx=dFdx(clip.z),zy=dFdy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0.0,0.0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    vec2 normalSlope=vec2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    vec2 nsx=(vec2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    vec2 nsy=(vec2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),vec2(max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    ivec2 q=ivec2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        ivec2 t=clamp(q+ivec2(x,y),ivec2(0,0),ivec2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        vec2 dq=vec2(t)+vec2(.5,.5)-uv;
        float linear=dot(grad,dq);
        float receiverDepth=clip.z+linear;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-linear,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
        }
        float storedDepth=texelFetch(sunShadow,t,0).r;
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
void main() {
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+params.emissiveFactor.xyz,
        outputAlpha);
}
)BH";
inline constexpr char kSunShadowEmissivePixelHlsl[] = R"BH(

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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 shadowProjection;float4 shadowViewport;float4 shadowX;float4 shadowY;float4 shadowZ;float4 shadowWorldX;float4 shadowWorldY;float4 shadowWorldZ;float4 shadowRasterParams;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    float3 clip=float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    float2 uv=float2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    float2 sx=ddx(uv),sy=ddy(uv);
    float zx=ddx(clip.z),zy=ddy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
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
                    sx=float2(cx.x,-cx.y)*(.5*shadowViewport.w);
            sy=float2(cy.x,-cy.y)*(.5*shadowViewport.w);
            zx=cx.z;zy=cy.z;
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0.0,0.0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    float2 normalSlope=float2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;

    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    float2 nsx=(float2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    float2 nsy=(float2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),float2(max(shadowRasterParams.x,0.0),max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    int2 q=int2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        int2 t=clamp(q+int2(x,y),int2(0,0),int2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        float2 dq=float2(t)+float2(.5,.5)-uv;
        float planeDepthDelta=dot(grad,dq);
        float receiverDepth=clip.z+planeDepthDelta;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
        }
        float storedDepth=sunShadow.Load(int3(t,0));
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;
    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float coverageAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5 &&
        coverageAlpha<alphaPolicy.y) discard;
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+(emissiveFactor.xyz*emissiveTexture.SampleLevel(emissiveSampler,input.uv,0).rgb),outputAlpha);
}
)BH";
inline constexpr char kSunShadowEmissivePixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 shadowProjection;vec4 shadowViewport;vec4 shadowX;vec4 shadowY;vec4 shadowZ;vec4 shadowWorldX;vec4 shadowWorldY;vec4 shadowWorldZ;vec4 shadowRasterParams;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    vec3 clip=vec3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    vec2 uv=vec2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    vec2 sx=dFdx(uv),sy=dFdy(uv);
    float zx=dFdx(clip.z),zy=dFdy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0.0,0.0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    vec2 normalSlope=vec2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    vec2 nsx=(vec2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    vec2 nsy=(vec2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),vec2(max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    ivec2 q=ivec2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        ivec2 t=clamp(q+ivec2(x,y),ivec2(0,0),ivec2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        vec2 dq=vec2(t)+vec2(.5,.5)-uv;
        float linear=dot(grad,dq);
        float receiverDepth=clip.z+linear;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-linear,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
        }
        float storedDepth=texelFetch(sunShadow,t,0).r;
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
void main() {
    vec3 n=normalize(fragNormal);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;
    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float coverageAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        coverageAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? coverageAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kSunShadowPbrPixelHlsl[] = R"BH(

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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
Texture2D<float> sunShadow : register(t12);
cbuffer SunShadowParams : register(b13) {float4 shadowProjection;float4 shadowViewport;float4 shadowX;float4 shadowY;float4 shadowZ;float4 shadowWorldX;float4 shadowWorldY;float4 shadowWorldZ;float4 shadowRasterParams;};
float3 receiverCoordinate(float px,float py,float deviceDepth){
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    return float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
}
float sunVisibility(float px,float py,float deviceDepth,float3 worldNormal,float2 receiverClipZW){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    float4 p=float4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    float3 clip=float3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    float2 uv=float2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    float2 sx=ddx(uv),sy=ddy(uv);
    float zx=ddx(clip.z),zy=ddy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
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
                    sx=float2(cx.x,-cx.y)*(.5*shadowViewport.w);
            sy=float2(cy.x,-cy.y)*(.5*shadowViewport.w);
            zx=cx.z;zy=cy.z;
                    det=sx.x*sy.y-sx.y*sy.x;
                    normalDx=nx;normalDy=ny;
                    normalVariation=length(nx)+length(ny);
                }
            }
        }
    }

    float2 grad=float2(0.0,0.0);
    if(abs(det)>1.e-8)grad=float2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    float2 normalSlope=float2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;

    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    float2 nsx=(float2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    float2 nsy=(float2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    float2 hx=float2(0,0),hy=float2(0,0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(abs(hx)<float2(1.e6,1.e6))&&all(abs(hy)<float2(1.e6,1.e6));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),float2(max(shadowRasterParams.x,0.0),max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    int2 q=int2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        int2 t=clamp(q+int2(x,y),int2(0,0),int2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        float2 dq=float2(t)+float2(.5,.5)-uv;
        float planeDepthDelta=dot(grad,dq);
        float receiverDepth=clip.z+planeDepthDelta;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-planeDepthDelta,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,planeDepthDelta-curved));
        }
        float storedDepth=sunShadow.Load(int3(t,0));
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
float4 PSMain(PixelInput input, bool frontFace : SV_IsFrontFace) : SV_TARGET {
    float3 n=normalize(input.normal);
    float3 t=input.tangent-n*dot(n,input.tangent);
    t=normalize(t);
    float3 b=normalize(cross(n,t))*input.tangentSign;
    float3 sampled=normalTexture.SampleLevel(normalSampler,input.uv,0).rgb;
    float3 tangentNormal=float3(
        (sampled.r*2.0-1.0)*roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (alphaPolicy.w>0.5 && !frontFace) n=-n;

    float3 v=normalize(viewDirection.xyz);
    float3 l=normalize(sceneDirection.xyz);
    float4 albedoSample=albedoTexture.SampleLevel(albedoSampler,input.uv,0);
    float combinedAlpha=saturate(albedoSample.a*alphaPolicy.x);
    if (alphaPolicy.z>0.5 && alphaPolicy.z<1.5)
        clip(combinedAlpha-alphaPolicy.y);
    float3 base=albedoSample.rgb*baseFactorMetallic.xyz;
    float4 mr=metallicRoughnessTexture.SampleLevel(
        metallicRoughnessSampler,input.uv,0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(input.position.x,input.position.y,input.position.z,input.normal,input.receiverClipZW);
    if(grid[1]!=0u)directRadiance+=localRadiance(input.position.x,input.position.y,input.position.z,n,rough,metal,base);
    float3 diagnosticEnvironment=float3(0,0,0);
    if (roughnessEnvScale.y>0.0) {
        float3 incoming=environment.SampleLevel(environmentSampler,n,0).rgb;
        diagnosticEnvironment=incoming*roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    return float4(
        directRadiance+diagnosticEnvironment+(emissiveFactor.xyz*emissiveTexture.SampleLevel(emissiveSampler,input.uv,0).rgb),outputAlpha);
}
)BH";
inline constexpr char kSunShadowPbrPixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
                ++evaluated;mask&=mask-1u;
            }
        }
    }
    return sum;
}
layout(set=0,binding=12) uniform sampler2D sunShadow;
layout(std140,set=0,binding=13) uniform SunShadowParams {vec4 shadowProjection;vec4 shadowViewport;vec4 shadowX;vec4 shadowY;vec4 shadowZ;vec4 shadowWorldX;vec4 shadowWorldY;vec4 shadowWorldZ;vec4 shadowRasterParams;};
float sunVisibility(float px,float py,float deviceDepth,vec3 worldNormal){
    if(shadowViewport.z<0.5)return 1.0;
    float depth=shadowProjection.w/(deviceDepth+shadowProjection.z);
    vec4 p=vec4((px*shadowViewport.x-1.0)*depth*shadowProjection.x,
        (1.0-py*shadowViewport.y)*depth*shadowProjection.y,-depth,1.0);
    vec3 clip=vec3(dot(p,shadowX),dot(p,shadowY),dot(p,shadowZ));
    vec2 uv=vec2(clip.x*.5+.5,.5-clip.y*.5)*shadowViewport.w;
    // Receiver-plane depth gradient in shadow texels. Evaluate derivatives
    // before the nonuniform bounds test. Each tap compares at its own center.
    vec2 sx=dFdx(uv),sy=dFdy(uv);
    float zx=dFdx(clip.z),zy=dFdy(clip.z);
    float det=sx.x*sy.y-sx.y*sy.x;
    vec2 grad=vec2(0.0,0.0);
    if(abs(det)>1.e-8)grad=vec2(zx*sy.y-zy*sx.y,sx.x*zy-sy.x*zx)/det;
    // Analytic slope of the unperturbed receiver normal in shadow texels.
    float xNorm2=max(dot(shadowWorldX.xyz,shadowWorldX.xyz),1.e-20);
    float yNorm2=max(dot(shadowWorldY.xyz,shadowWorldY.xyz),1.e-20);
    float depthNorm2=max(dot(shadowWorldZ.xyz,shadowWorldZ.xyz),1.e-20);
    float nz=dot(worldNormal,shadowWorldZ.xyz)/depthNorm2;
    float safeNz=abs(nz)>1.e-8?nz:(nz<0.0?-1.e-8:1.e-8);
    float scale=2.0/shadowViewport.w;
    vec2 normalSlope=vec2(-dot(worldNormal,shadowWorldX.xyz)/xNorm2,
        dot(worldNormal,shadowWorldY.xyz)/yNorm2)*scale/safeNz;
    if((abs(det)<=1.e-8||dot(grad,grad)<1.e-14)&&abs(nz)>1.e-8)grad=normalSlope;
    vec3 normalDx=dFdx(worldNormal),normalDy=dFdy(worldNormal);
    float normalVariation=length(normalDx)+length(normalDy);
    float nzDx=dot(normalDx,shadowWorldZ.xyz)/depthNorm2;
    float nzDy=dot(normalDy,shadowWorldZ.xyz)/depthNorm2;
    vec2 nsx=(vec2(-dot(normalDx,shadowWorldX.xyz)/xNorm2,
        dot(normalDx,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDx)/safeNz;
    vec2 nsy=(vec2(-dot(normalDy,shadowWorldX.xyz)/xNorm2,
        dot(normalDy,shadowWorldY.xyz)/yNorm2)*scale-normalSlope*nzDy)/safeNz;
    vec2 hx=vec2(0),hy=vec2(0);
    bool curvatureValid=abs(nz)>1.e-8&&abs(det)>1.e-8&&normalVariation>1.e-6;
    if(curvatureValid){
        hx=(nsx*sy.y-nsy*sx.y)/det;
        hy=(nsy*sx.x-nsx*sy.x)/det;
        curvatureValid=all(lessThan(abs(hx),vec2(1.e6)))&&all(lessThan(abs(hy),vec2(1.e6)));
    }
    // Classic fitted map has different world texel sizes on each axis.
    float worldTexel=scale/min(sqrt(xNorm2),sqrt(yNorm2));
    float limit=worldTexel*sqrt(depthNorm2);
    float rasterTolerance=min(dot(abs(grad),vec2(max(shadowRasterParams.x,0.0))),limit);
    if(abs(clip.x)>1.0||abs(clip.y)>1.0||clip.z<0.0||clip.z>1.0)return 1.0;
    ivec2 q=ivec2(uv);
    int radius=shadowViewport.z>1.5?1:0;
    float sum=0.0,totalWeight=0.0;
    bool anyBlockedTap=false;
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
        ivec2 t=clamp(q+ivec2(x,y),ivec2(0,0),ivec2(int(shadowViewport.w)-1,int(shadowViewport.w)-1));
        vec2 dq=vec2(t)+vec2(.5,.5)-uv;
        float linear=dot(grad,dq);
        float receiverDepth=clip.z+linear;
        float weight=1.0;
        if(curvatureValid){
            float curved=dot(normalSlope,dq)+.75*dot(dq,hx*dq.x+hy*dq.y)
                -dot(abs(grad-normalSlope),abs(dq));
            receiverDepth+=clamp(curved-linear,-limit,0.0);
            if(x!=0||y!=0)weight=1.0-smoothstep(.75*limit,limit,max(0.0,linear-curved));
        }
        float storedDepth=texelFetch(sunShadow,t,0).r;
        // A clear texel contains no caster. Plane extrapolation at the
        // far depth boundary must not turn an empty tap into an occluder.
        float bias=0.0001;
        bool visible=storedDepth>=1.0||receiverDepth-bias-rasterTolerance<=storedDepth;
        if(curvatureValid&&radius>0)totalWeight+=weight;
        if(visible)sum+=weight;
        else if(weight>0.0)anyBlockedTap=true;
    }
    if(!anyBlockedTap)return 1.0;
    return sum/((curvatureValid&&radius>0)?max(totalWeight,1.e-8):float((2*radius+1)*(2*radius+1)));
}
void main() {
    vec3 n=normalize(fragNormal);
    vec3 t=normalize(fragTangent-n*dot(n,fragTangent));
    vec3 b=normalize(cross(n,t))*fragTangentSign;
    vec3 sampled=textureLod(normalTexture,fragUv,0.0).rgb;
    vec3 tangentNormal=vec3(
        (sampled.r*2.0-1.0)*params.roughnessEnvScale.z,
        (sampled.g*2.0-1.0)*params.roughnessEnvScale.z,
        sampled.b*2.0-1.0);
    tangentNormal=normalize(tangentNormal);
    n=normalize(t*tangentNormal.x+b*tangentNormal.y+n*tangentNormal.z);
    if (params.alphaPolicy.w>0.5 && !gl_FrontFacing) n=-n;

    vec3 v=normalize(params.viewDirection.xyz);
    vec3 l=normalize(sceneLighting.directionToLight.xyz);
    vec4 albedoSample=textureLod(albedoTexture,fragUv,0.0);
    float combinedAlpha=clamp(
        albedoSample.a*params.alphaPolicy.x,0.0,1.0);
    if (params.alphaPolicy.z>0.5 && params.alphaPolicy.z<1.5 &&
        combinedAlpha<params.alphaPolicy.y) discard;
    vec3 base=albedoSample.rgb*params.baseFactorMetallic.xyz;
    vec4 mr=textureLod(metallicRoughnessTexture,fragUv,0.0);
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
    if(shadowViewport.z>0.5)directRadiance*=sunVisibility(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal);
    if(grid[1]!=0u)directRadiance+=localRadiance(gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,n,rough,metal,base);
    vec3 diagnosticEnvironment=vec3(0.0);
    if (params.roughnessEnvScale.y>0.0) {
        vec3 incoming=textureLod(environment,n,0.0).rgb;
        diagnosticEnvironment=incoming*params.roughnessEnvScale.y*base*(1.0-metal);
    }
    float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
    outColor=vec4(
        directRadiance+diagnosticEnvironment+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),
        outputAlpha);
}
)BH";
inline constexpr char kShadowAtlasReceiverPixelHlsl[] = R"BH(
Texture2D<float> shadowDepth : register(t3);
cbuffer ShadowReceiver : register(b5) { float4 params; uint4 slots; }
float4 PSMain(float4 position:SV_POSITION):SV_TARGET {
    float visibility=1.0;
    if(params.x>0.5){
        int2 pixel=int2(position.xy);
        // Logical window is 2x2, row zero in screen space maps to
        // the higher light-space Y page. Never filter across slots.
        int interior=int(params.z)-2*int(params.w);
        int2 logical=pixel/interior;
        uint slot=slots[(1-logical.y)*2+logical.x];
        if(slot>=4u){
            return float4(2.125,1.25,1,1);
        }
        pixel=pixel-logical*interior+int2(int(params.w),int(params.w));
        int2 base=int2(int(slot%2u),int(slot/2u))*int(params.z);
        int radius=params.x>1.5?1:0;
        float sum=0.0;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            int2 q=clamp(pixel+int2(x,y),int2(0,0),int2(int(params.z)-1,int(params.z)-1));
            sum+=(position.z-params.y<=shadowDepth.Load(int3(base+q,0)))?1.0:0.0;
        }
        visibility=sum/float((2*radius+1)*(2*radius+1));
    }
    return float4(float3(.125,.25,.5)+visibility*float3(2,1,.5),1);
}
)BH";
inline constexpr char kShadowAtlasReceiverPixelGlsl[] = R"BH(#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform ShadowReceiver {vec4 params; uvec4 slots;};
layout(location=0) out vec4 outColor;
void main(){
    float visibility=1.0;
    if(params.x>0.5){
        ivec2 pixel=ivec2(gl_FragCoord.xy);
        // Logical window is 2x2, row zero in screen space maps to
        // the higher light-space Y page. Never filter across slots.
        int interior=int(params.z)-2*int(params.w);
        ivec2 logical=pixel/interior;
        uint slot=slots[(1-logical.y)*2+logical.x];
        if(slot>=4u){
            outColor=vec4(2.125,1.25,1,1);return;
        }
        pixel=pixel-logical*interior+ivec2(int(params.w),int(params.w));
        ivec2 base=ivec2(int(slot%2u),int(slot/2u))*int(params.z);
        int radius=params.x>1.5?1:0;
        float sum=0.0;
        for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
            ivec2 q=clamp(pixel+ivec2(x,y),ivec2(0),ivec2(int(params.z)-1));
            sum+=(gl_FragCoord.z-params.y<=texelFetch(shadowDepth,base+q,0).r)?1.0:0.0;
        }
        visibility=sum/float((2*radius+1)*(2*radius+1));
    }
    outColor=vec4(vec3(.125,.25,.5)+visibility*vec3(2,1,.5),1);
}
)BH";
inline constexpr char kPointShadowReceiverPixelHlsl[] = R"BH(
Texture2D<float> shadowDepth:register(t3);
cbuffer PointShadowTable:register(b5){float4 lightRadius;float4 projection;uint4 atlasLayout;uint4 slots0;uint4 slots1;float4 receivers[48];}
float PointShadowVisibilityV1(float3 world){
    float3 q=world-lightRadius.xyz,a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<projection.x||dot(q,q)>lightRadius.w*lightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?slots0[f]:slots1[f-4u];
    if(slot>=atlasLayout.z)return 1.0;
    float2 p;
    if(f==0u)p=float2(-q.z,q.y);else if(f==1u)p=float2(q.z,q.y);
    else if(f==2u)p=float2(q.x,-q.z);else if(f==3u)p=float2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=float2(-q.x,q.y);
    float2 uv=0.5+float2(p.x,-p.y)/(2.0*z*projection.y);
    int tile=int(atlasLayout.x);
    int2 local=clamp(int2(floor(uv*tile)),int2(0,0),int2(tile-1,tile-1));
    int2 base=int2(slot%atlasLayout.y,slot/atlasLayout.y)*tile;
    float depth=lightRadius.w/(lightRadius.w-projection.x)*(1.0-projection.x/z);
    if(projection.w<0.5)return depth-projection.z<=shadowDepth.Load(int3(base+local,0))?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    float2 center=uv*tile-0.5;
    int2 origin=int2(floor(center));
    float2 t=frac(center);
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        int2 tap=clamp(origin+int2(x,y),int2(0,0),int2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth-projection.z<=shadowDepth.Load(int3(base+tap,0))?1.0:0.0);
    }
    return visibility;
}
float4 PSMain(float4 position:SV_POSITION):SV_TARGET{
    uint i=uint(position.y)*6u+uint(position.x);
    float visibility=PointShadowVisibilityV1(receivers[min(i,47u)].xyz);
    return float4(visibility,0.75*visibility,0.25,1.0);
}
)BH";
inline constexpr char kPointShadowReceiverPixelGlsl[] = R"BH(#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform PointShadowTable {vec4 lightRadius;vec4 projection;uvec4 atlasLayout;uvec4 slots0;uvec4 slots1;vec4 receivers[48];};
layout(location=0) out vec4 outColor;
float PointShadowVisibilityV1(vec3 world){
    vec3 q=world-lightRadius.xyz,a=abs(q);
    uint axis=a.x>=a.y&&a.x>=a.z?0u:(a.y>=a.z?1u:2u);
    float z=a[axis];
    if(z<projection.x||dot(q,q)>lightRadius.w*lightRadius.w)return 1.0;
    uint f=axis*2u+(q[axis]<0?1u:0u);
    uint slot=f<4u?slots0[f]:slots1[f-4u];
    if(slot>=atlasLayout.z)return 1.0;
    vec2 p;
    if(f==0u)p=vec2(-q.z,q.y);else if(f==1u)p=vec2(q.z,q.y);
    else if(f==2u)p=vec2(q.x,-q.z);else if(f==3u)p=vec2(q.x,q.z);
    else if(f==4u)p=q.xy;else p=vec2(-q.x,q.y);
    vec2 uv=0.5+vec2(p.x,-p.y)/(2.0*z*projection.y);
    int tile=int(atlasLayout.x);
    ivec2 local=clamp(ivec2(floor(uv*tile)),ivec2(0),ivec2(tile-1));
    ivec2 base=ivec2(slot%atlasLayout.y,slot/atlasLayout.y)*tile;
    float depth=lightRadius.w/(lightRadius.w-projection.x)*(1.0-projection.x/z);
    if(projection.w<0.5)return depth-projection.z<=texelFetch(shadowDepth,base+local,0).r?1.0:0.0;
    // Four independent point comparisons, bilinearly weighted. Clamp in
    // tile-local coordinates; never sample an adjacent atlas allocation.
    vec2 center=uv*tile-0.5;
    ivec2 origin=ivec2(floor(center));
    vec2 t=fract(center);
    float visibility=0.0;
    for(int y=0;y<2;++y)for(int x=0;x<2;++x){
        ivec2 tap=clamp(origin+ivec2(x,y),ivec2(0,0),ivec2(tile-1,tile-1));
        float w=(x==0?1.0-t.x:t.x)*(y==0?1.0-t.y:t.y);
        visibility+=w*(depth-projection.z<=texelFetch(shadowDepth,base+tap,0).r?1.0:0.0);
    }
    return visibility;
}
void main(){
    uint i=uint(gl_FragCoord.y)*6u+uint(gl_FragCoord.x);
    float visibility=PointShadowVisibilityV1(receivers[min(i,47u)].xyz);
    outColor=vec4(visibility,0.75*visibility,0.25,1.0);
}
)BH";
// World-space interpolant is perspective-correct. Receiver geometry is
// already in world space in this native reference.
inline constexpr char kShadowClipmapVertexHlsl[] = R"BH(
cbuffer Transform : register(b0) {row_major float4x4 worldViewProjection;}
struct Out {float4 position:SV_POSITION;float3 world:TEXCOORD0;};
Out VSMain(float3 position:POSITION){Out o;o.position=mul(float4(position,1),worldViewProjection);o.world=position;return o;}
)BH";
inline constexpr char kShadowClipmapVertexGlsl[] = R"BH(#version 450
layout(push_constant) uniform Push {mat4 worldViewProjection;} pushConstants;
layout(location=0) in vec3 position;
layout(location=0) out vec3 world;
void main(){world=position;gl_Position=pushConstants.worldViewProjection*vec4(position,1);gl_Position.y=-gl_Position.y;}
)BH";
inline constexpr char kShadowClipmapPixelHlsl[] = R"BH(
Texture2D<float> shadowDepth:register(t3);
cbuffer ShadowTable:register(b5){float4 params;uint4 tableLayout;float4 lightRight;float4 lightUp;float4 lightDepth;float4 levels[4];uint4 slots[16];}
float4 PSMain(float4 position:SV_POSITION,float3 world:TEXCOORD0):SV_TARGET{
    float visibility=1.0,selected=0.25;
    if(params.x>0.5){
        float2 xy=float2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
        float z=dot(float4(world,1.0),lightDepth);
        if(z>=0.0&&z<=1.0)for(uint l=0u;l<tableLayout.x;++l){
            float size=levels[l].z*params.z;
            float2 page=floor(xy/size);
            float2 local=page-levels[l].xy;
            if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
            uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x);
            uint slot=slots[index/4u][index%4u];
            if(slot>=tableLayout.w)continue;
            float physical=params.z+2.0*params.w;
            float2 fractional=xy/size-page;
            int2 pixel=int2(floor(float2(fractional.x,1.0-fractional.y)*params.z+params.w));
            int2 base=int2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
            int radius=params.x>1.5?1:0;
            float sum=0.0;
            for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
                int2 q=clamp(pixel+int2(x,y),int2(0,0),int2(int(physical)-1,int(physical)-1));
                float stored=shadowDepth.Load(int3(base+q,0));
                sum+=(stored>=1.0||z-params.y<=stored)?1.0:0.0;
            }
            visibility=sum/float((2*radius+1)*(2*radius+1));
            selected=1.0/float(l+1u);
            break;
        }
    }
    // Alpha is diagnostic level selection, not a production material alpha.
    return float4(float3(.125,.25,.5)+visibility*float3(2,1,.5),selected);
}
)BH";
inline constexpr char kShadowClipmapPixelGlsl[] = R"BH(#version 450
layout(set=0,binding=3) uniform sampler2D shadowDepth;
layout(std140,set=0,binding=5) uniform ShadowTable {vec4 params;uvec4 tableLayout;vec4 lightRight;vec4 lightUp;vec4 lightDepth;vec4 levels[4];uvec4 slots[16];};
layout(location=0) in vec3 world;
layout(location=0) out vec4 outColor;
void main(){
    float visibility=1.0,selected=0.25;
    if(params.x>0.5){
        vec2 xy=vec2(dot(world,lightRight.xyz),dot(world,lightUp.xyz));
        float z=dot(vec4(world,1.0),lightDepth);
        if(z>=0.0&&z<=1.0)for(uint l=0u;l<tableLayout.x;++l){
            float size=levels[l].z*params.z;
            vec2 page=floor(xy/size);
            vec2 local=page-levels[l].xy;
            if(local.x<0.0||local.y<0.0||local.x>=float(tableLayout.y)||local.y>=float(tableLayout.y))continue;
            uint index=l*16u+uint(local.y)*tableLayout.y+uint(local.x);
            uint slot=slots[index/4u][index%4u];
            if(slot>=tableLayout.w)continue;
            float physical=params.z+2.0*params.w;
            vec2 fractional=xy/size-page;
            ivec2 pixel=ivec2(floor(vec2(fractional.x,1.0-fractional.y)*params.z+params.w));
            ivec2 base=ivec2(int(slot%tableLayout.z),int(slot/tableLayout.z))*int(physical);
            int radius=params.x>1.5?1:0;
            float sum=0.0;
            for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x){
                ivec2 q=clamp(pixel+ivec2(x,y),ivec2(0,0),ivec2(int(physical)-1,int(physical)-1));
                float stored=texelFetch(shadowDepth,base+q,0).r;
                sum+=(stored>=1.0||z-params.y<=stored)?1.0:0.0;
            }
            visibility=sum/float((2*radius+1)*(2*radius+1));
            selected=1.0/float(l+1u);
            break;
        }
    }
    // Alpha is diagnostic level selection, not a production material alpha.
    outColor= vec4(vec3(.125,.25,.5)+visibility*vec3(2,1,.5),selected);
}
)BH";
inline constexpr char kSunClipmapTexturedPixelHlsl[] = R"BH(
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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapTexturedPixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapNormalPixelHlsl[] = R"BH(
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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapNormalPixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapEmissivePixelHlsl[] = R"BH(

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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapEmissivePixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapPbrPixelHlsl[] = R"BH(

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
float3 lightValue(uint index,float3 p,float3 n,float3 v,float rough,float metal,float3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(firstbitlow(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
inline constexpr char kSunClipmapPbrPixelGlsl[] = R"BH(#version 450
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
vec3 lightValue(uint index,vec3 p,vec3 n,vec3 v,float rough,float metal,vec3 base){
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
        for(uint i=0u;i<grid[1];++i)sum+=lightValue(i,pos,n,v,rough,metal,base);
        evaluated=grid[1];
    }else{
        uint begin=grid[7];
        for(uint w=0u;w<words;++w){
            uint mask=grid[begin+x*words+w]&grid[begin+(nx+y)*words+w]&grid[begin+(nx+ny+z)*words+w];
            while(mask!=0u){
                uint b=uint(findLSB(mask));
                sum+=lightValue(w*32u+b,pos,n,v,rough,metal,base);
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
