#pragma once
// Horizon One H0.1: graphics texture-sampling proof, not production material
// shaders. D3D12 t0/s0; Vulkan set=0 binding=0 combined sampler.
namespace black::horizon::shaders {
inline constexpr char kSampledPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t0);
SamplerState colorSampler : register(s0);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler, float2(0.5,0.5), 0.0);
}
)BH";
inline constexpr char kSampledPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(0.5,0.5),0.0);
}
)BH";

// H0.1C.2 shader deliberately binds at logical resource slot 3, proving
// that the versioned layout maps to HLSL t3/s3 and Vulkan set=0,binding=3.
inline constexpr char kSampledLayoutPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t3);
SamplerState colorSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler, float2(0.5,0.5), 0.0);
}
)BH";
inline constexpr char kSampledLayoutPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(0.5,0.5),0.0);
}
)BH";

// H1.0B.5: fixed outside-[0,1] UV probe. A 2x2 texture sampled at
// (1.25,1.25) distinguishes all four independent U/V Repeat/Clamp modes.
// The pipeline still carries the production Texture2D@3 + UBO@5 + Cube@7
// layout so per-binding sampler state is tested.
inline constexpr char kAddressProbePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t3);
SamplerState colorSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler,float2(1.25,1.25),0.0);
}
)BH";
inline constexpr char kAddressProbePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(1.25,1.25),0.0);
}
)BH";

// H1.0B.6: explicit LOD1 probe for uploaded Texture2D mip chains.
inline constexpr char kMipProbePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D colorTexture : register(t3);
SamplerState colorSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    return colorTexture.SampleLevel(colorSampler,float2(0.5,0.5),1.0);
}
)BH";
inline constexpr char kMipProbePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D colorTexture;
void main() {
    outColor = textureLod(colorTexture,vec2(0.5,0.5),1.0);
}
)BH";

 // H0.1C.3: two sampled Texture2Ds + a real 256-byte uniform buffer.
 // Logical slots: texture A = 3, weights = 5, texture B = 7.
 // The same per-draw resource layout is consumed by D3D12 and Vulkan.
inline constexpr char kTextureLightPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D textureA : register(t3);
SamplerState samplerA : register(s3);
Texture2D textureB : register(t7);
SamplerState samplerB : register(s7);
cbuffer LightingWeights : register(b5) { float4 weights; };
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 a = textureA.SampleLevel(samplerA, float2(0.5,0.5), 0).rgb;
    float3 b = textureB.SampleLevel(samplerB, float2(0.5,0.5), 0).rgb;
    return float4(a*weights.x + b*weights.y, 1.0);
}
)BH";
inline constexpr char kTextureLightPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D textureA;
layout(set=0,binding=7) uniform sampler2D textureB;
layout(set=0,binding=5,std140) uniform LightingWeights {
    vec4 weights;
} light;
void main() {
    vec3 a = textureLod(textureA, vec2(0.5,0.5), 0).rgb;
    vec3 b = textureLod(textureB, vec2(0.5,0.5), 0).rgb;
    outColor = vec4(a*light.weights.x + b*light.weights.y, 1.0);
}
)BH";

 // H0.2A: prove that an HDR fragment output survives in a 16-bit float
 // render target *before* display mapping. Output contains R=4.0 (>1).
inline constexpr char kHdrRadiancePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
float4 PSMain(PixelInput input) : SV_TARGET {
    return float4(4.0, 1.0, 0.25, 1.0);
}
)BH";
inline constexpr char kHdrRadiancePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
void main() {
    outColor = vec4(4.0, 1.0, 0.25, 1.0);
}
)BH";

// H0.2C.3B.2: one material Texture2D + HDR environment Cube +
// real descriptor-backed light weights, in ONE fragment draw.
// This proves correct typed resource binding, not a physically based BRDF.
// Logical resources: albedo t3/s3, light b5, environment t7/s7.
inline constexpr char kEnvironmentMaterialPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D albedoMap : register(t3);
SamplerState albedoSampler : register(s3);
TextureCube environment : register(t7);
SamplerState environmentSampler : register(s7);
cbuffer EnvironmentWeights : register(b5) { float4 weights; };
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 albedo = albedoMap.SampleLevel(albedoSampler,float2(0.5,0.5),0.0).rgb;
    float3 radiance = environment.SampleLevel(environmentSampler,
                                             normalize(input.color),0.0).rgb;
    float3 sum = albedo * weights.x + radiance * weights.y;
    return float4(sum/(1.0+sum),1.0);
}
)BH";
inline constexpr char kEnvironmentMaterialPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D albedoMap;
layout(set=0,binding=7) uniform samplerCube environment;
layout(set=0,binding=5,std140) uniform EnvironmentWeights { vec4 weights; } light;
void main() {
    vec3 albedo = textureLod(albedoMap,vec2(0.5,0.5),0.0).rgb;
    vec3 radiance = textureLod(environment,normalize(direction),0.0).rgb;
    vec3 sum = albedo * light.weights.x + radiance * light.weights.y;
    outColor = vec4(sum/(vec3(1.0)+sum),1.0);
}
)BH";

// Tone mapping is explicit, after HDR sampling, into a separate RGBA8
// output: Reinhard linear x/(1+x). This fixture is not the production
// filmic tonemapper or sRGB display transform.
inline constexpr char kHdrTonePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D hdrTexture : register(t0);
SamplerState hdrSampler : register(s0);
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 radiance = hdrTexture.SampleLevel(hdrSampler, float2(0.5,0.5), 0.0).rgb;
    return float4(radiance/(1.0+radiance), 1.0);
}
)BH";
inline constexpr char kHdrTonePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D hdrTexture;
void main() {
    vec3 radiance = textureLod(hdrTexture, vec2(0.5,0.5), 0.0).rgb;
    outColor = vec4(radiance/(vec3(1.0)+radiance), 1.0);
}
)BH";

 // H0.2B: direction-addressed RGBA16_Float cubemap, explicit mip sampling.
 // The vertex COLOR is an arbitrary signed 3D direction (not display RGB).
inline constexpr char kCubeLod0PixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
TextureCube environment : register(t3);
SamplerState environmentSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 hdr = environment.SampleLevel(environmentSampler, normalize(input.color), 0.0).rgb;
    return float4(hdr/(1.0+hdr), 1.0);
}
)BH";
inline constexpr char kCubeLod1PixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
TextureCube environment : register(t3);
SamplerState environmentSampler : register(s3);
float4 PSMain(PixelInput input) : SV_TARGET {
    float3 hdr = environment.SampleLevel(environmentSampler, normalize(input.color), 1.0).rgb;
    return float4(hdr/(1.0+hdr), 1.0);
}
)BH";
inline constexpr char kCubeLod0PixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform samplerCube environment;
void main() {
    vec3 hdr = textureLod(environment, normalize(direction), 0.0).rgb;
    outColor = vec4(hdr/(vec3(1.0)+hdr),1.0);
}
)BH";
inline constexpr char kCubeLod1PixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 direction;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform samplerCube environment;
void main() {
    vec3 hdr = textureLod(environment, normalize(direction), 1.0).rgb;
    outColor = vec4(hdr/(vec3(1.0)+hdr),1.0);
}
)BH";

// H0.2C.3B: scene-wide per-pixel HDR composite. Expects a fragment-sampled
// RGBA16_Float scene target at logical Texture2D slot zero. Exposure comes
// from identical RGB vertex attributes of the full-screen triangle.
// Deliberately simple linear Reinhard operator, NOT final ACES/sRGB output.
inline constexpr char kHdrSceneCompositePixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D sceneHdr : register(t0);
SamplerState sceneSampler : register(s0);
float4 PSMain(PixelInput input) : SV_TARGET {
    uint width, height;
    sceneHdr.GetDimensions(width,height);
    float2 uv = input.position.xy / max(float2(width,height),float2(1.0,1.0));
    float3 hdr = max(sceneHdr.SampleLevel(sceneSampler,uv,0.0).rgb,float3(0.0,0.0,0.0));
    float exposure = max(input.color.r,0.00001);
    float3 scaledRadiance = hdr * exposure;
    return float4(scaledRadiance / (1.0 + scaledRadiance), 1.0);
}
)BH";
inline constexpr char kHdrSceneCompositePixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D sceneHdr;
void main() {
    vec2 uv = gl_FragCoord.xy / vec2(textureSize(sceneHdr,0));
    vec3 hdr = max(textureLod(sceneHdr,uv,0.0).rgb,vec3(0.0));
    float exposure = max(fragColor.r,0.00001);
    vec3 linear = hdr * exposure;
    outColor = vec4(linear / (vec3(1.0) + linear), 1.0);
}
)BH";
// Final SDR display adjustment. The input is the materialized RGBA8_UNORM
// tone-map output; integer pixel loads avoid resampling and sRGB decoding.
// Fullscreen vertex RGB carries brightness, contrast and saturation.
inline constexpr char kDisplayAdjustmentPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; nointerpolation float3 color : COLOR; };
Texture2D<float4> displayColor : register(t0);
float4 PSMain(PixelInput input) : SV_TARGET {
    float4 src = displayColor.Load(int3(int2(input.position.xy),0));
    float luma = dot(src.rgb,float3(0.2126,0.7152,0.0722));
    float3 adjusted = luma + (src.rgb-luma)*input.color.b;
    adjusted = ((adjusted-0.5)*input.color.g+0.5)*input.color.r;
    return float4(saturate(adjusted),src.a);
}
)BH";
inline constexpr char kDisplayAdjustmentPixelGlsl[] = R"BH(#version 450
layout(location=0) flat in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D displayColor;
void main() {
    vec4 src = texelFetch(displayColor,ivec2(gl_FragCoord.xy),0);
    float luma = dot(src.rgb,vec3(0.2126,0.7152,0.0722));
    vec3 adjusted = luma + (src.rgb-luma)*fragColor.b;
    adjusted = ((adjusted-0.5)*fragColor.g+0.5)*fragColor.r;
    outColor = vec4(clamp(adjusted,0.0,1.0),src.a);
}
)BH";

// Edge-aware, tone-mapped spatial reconstruction. Opt-in; not temporal AA.
inline constexpr char kHdrSceneSpatialAAPixelHlsl[] = R"BH(struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D<float4> sceneHdr : register(t0);
SamplerState sceneSampler : register(s0);

float3 mappedAt(int2 p,int2 size,float exposure){
    float3 radiance=max(sceneHdr.Load(int3(clamp(p,int2(0,0),size-int2(1,1)),0)).rgb,float3(0,0,0))*exposure;
    return radiance/(float3(1,1,1)+radiance);
}
float perceptualLuma(float3 c){return sqrt(max(dot(c,float3(0.2126,0.7152,0.0722)),0.0));}
float3 mappedBilinear(float2 p,int2 size,float exposure){
    int2 i=int2(floor(p));float2 f=p-float2(i);
    float3 a=lerp(mappedAt(i,size,exposure),mappedAt(i+int2(1,0),size,exposure),f.x);
    float3 b=lerp(mappedAt(i+int2(0,1),size,exposure),mappedAt(i+int2(1,1),size,exposure),f.x);
    return lerp(a,b,f.y);
}
float3 spatialAA(int2 p,int2 size,float exposure){
    float3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+int2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+int2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+int2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+int2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    float2 tangent=float2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    float3 a=mappedBilinear(float2(p)-tangent*0.65,size,exposure);
    float3 b=mappedBilinear(float2(p)+tangent*0.65,size,exposure);
    float3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return lerp(center,candidate,strength);
}
float4 PSMain(PixelInput input) : SV_TARGET {
    uint w,h;sceneHdr.GetDimensions(w,h);
    return float4(spatialAA(int2(input.position.xy),int2(w,h),max(input.color.r,0.00001)),1.0);
}
)BH";
inline constexpr char kHdrSceneSpatialAAPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D sceneHdr;

vec3 mappedAt(ivec2 p,ivec2 size,float exposure){
    vec3 radiance=max(texelFetch(sceneHdr,clamp(p,ivec2(0,0),size-ivec2(1,1)),0).rgb,vec3(0,0,0))*exposure;
    return radiance/(vec3(1,1,1)+radiance);
}
float perceptualLuma(vec3 c){return sqrt(max(dot(c,vec3(0.2126,0.7152,0.0722)),0.0));}
vec3 mappedBilinear(vec2 p,ivec2 size,float exposure){
    ivec2 i=ivec2(floor(p));vec2 f=p-vec2(i);
    vec3 a=mix(mappedAt(i,size,exposure),mappedAt(i+ivec2(1,0),size,exposure),f.x);
    vec3 b=mix(mappedAt(i+ivec2(0,1),size,exposure),mappedAt(i+ivec2(1,1),size,exposure),f.x);
    return mix(a,b,f.y);
}
vec3 spatialAA(ivec2 p,ivec2 size,float exposure){
    vec3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+ivec2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+ivec2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+ivec2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+ivec2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    vec2 tangent=vec2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    vec3 a=mappedBilinear(vec2(p)-tangent*0.65,size,exposure);
    vec3 b=mappedBilinear(vec2(p)+tangent*0.65,size,exposure);
    vec3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return mix(center,candidate,strength);
}
void main(){
    outColor=vec4(spatialAA(ivec2(gl_FragCoord.xy),textureSize(sceneHdr,0),max(fragColor.r,0.00001)),1.0);
}
)BH";
// Optional ACES-inspired fit, edge reconstruction and explicit SDR transfer.
inline constexpr char kHdrSceneFilmicPixelHlsl[] = R"BH(struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D<float4> sceneHdr : register(t0);
SamplerState sceneSampler : register(s0);

float3 mappedAt(int2 p,int2 size,float exposure){
    float3 radiance=max(sceneHdr.Load(int3(clamp(p,int2(0,0),size-int2(1,1)),0)).rgb,float3(0,0,0))*exposure;
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
float perceptualLuma(float3 c){return sqrt(max(dot(c,float3(0.2126,0.7152,0.0722)),0.0));}
float3 mappedBilinear(float2 p,int2 size,float exposure){
    int2 i=int2(floor(p));float2 f=p-float2(i);
    float3 a=lerp(mappedAt(i,size,exposure),mappedAt(i+int2(1,0),size,exposure),f.x);
    float3 b=lerp(mappedAt(i+int2(0,1),size,exposure),mappedAt(i+int2(1,1),size,exposure),f.x);
    return lerp(a,b,f.y);
}
float3 spatialAA(int2 p,int2 size,float exposure){
    float3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+int2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+int2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+int2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+int2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    float2 tangent=float2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    float3 a=mappedBilinear(float2(p)-tangent*0.65,size,exposure);
    float3 b=mappedBilinear(float2(p)+tangent*0.65,size,exposure);
    float3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return lerp(center,candidate,strength);
}
float3 encodeDisplay(float3 c){
    c=clamp(c,0.0,1.0);
    float3 lo=12.92*c;
    float3 hi=1.055*pow(c,float3(1.0/2.4,1.0/2.4,1.0/2.4))-0.055;
    return float3(c.x<=0.0031308?lo.x:hi.x,c.y<=0.0031308?lo.y:hi.y,c.z<=0.0031308?lo.z:hi.z);
}
float4 PSMain(PixelInput input) : SV_TARGET {
    uint w,h;sceneHdr.GetDimensions(w,h);
    return float4(encodeDisplay(spatialAA(int2(input.position.xy),int2(w,h),max(input.color.r,0.00001))),1.0);
}
)BH";
inline constexpr char kHdrSceneFilmicPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D sceneHdr;

vec3 mappedAt(ivec2 p,ivec2 size,float exposure){
    vec3 radiance=max(texelFetch(sceneHdr,clamp(p,ivec2(0,0),size-ivec2(1,1)),0).rgb,vec3(0,0,0))*exposure;
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
float perceptualLuma(vec3 c){return sqrt(max(dot(c,vec3(0.2126,0.7152,0.0722)),0.0));}
vec3 mappedBilinear(vec2 p,ivec2 size,float exposure){
    ivec2 i=ivec2(floor(p));vec2 f=p-vec2(i);
    vec3 a=mix(mappedAt(i,size,exposure),mappedAt(i+ivec2(1,0),size,exposure),f.x);
    vec3 b=mix(mappedAt(i+ivec2(0,1),size,exposure),mappedAt(i+ivec2(1,1),size,exposure),f.x);
    return mix(a,b,f.y);
}
vec3 spatialAA(ivec2 p,ivec2 size,float exposure){
    vec3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+ivec2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+ivec2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+ivec2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+ivec2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    vec2 tangent=vec2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    vec3 a=mappedBilinear(vec2(p)-tangent*0.65,size,exposure);
    vec3 b=mappedBilinear(vec2(p)+tangent*0.65,size,exposure);
    vec3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return mix(center,candidate,strength);
}
vec3 encodeDisplay(vec3 c){
    c=clamp(c,0.0,1.0);
    vec3 lo=12.92*c;
    vec3 hi=1.055*pow(c,vec3(1.0/2.4,1.0/2.4,1.0/2.4))-0.055;
    return vec3(c.x<=0.0031308?lo.x:hi.x,c.y<=0.0031308?lo.y:hi.y,c.z<=0.0031308?lo.z:hi.z);
}
void main(){
    outColor=vec4(encodeDisplay(spatialAA(ivec2(gl_FragCoord.xy),textureSize(sceneHdr,0),max(fragColor.r,0.00001))),1.0);
}
)BH";
// Opt-in bounded HDR glare with filmic output.
inline constexpr char kHdrSceneBloomPixelHlsl[] = R"BH(struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D<float4> sceneHdr : register(t0);
SamplerState sceneSampler : register(s0);

float3 mappedAt(int2 p,int2 size,float exposure){
    float3 radiance=max(sceneHdr.Load(int3(clamp(p,int2(0,0),size-int2(1,1)),0)).rgb,float3(0,0,0))*exposure;
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
float perceptualLuma(float3 c){return sqrt(max(dot(c,float3(0.2126,0.7152,0.0722)),0.0));}
float3 mappedBilinear(float2 p,int2 size,float exposure){
    int2 i=int2(floor(p));float2 f=p-float2(i);
    float3 a=lerp(mappedAt(i,size,exposure),mappedAt(i+int2(1,0),size,exposure),f.x);
    float3 b=lerp(mappedAt(i+int2(0,1),size,exposure),mappedAt(i+int2(1,1),size,exposure),f.x);
    return lerp(a,b,f.y);
}
float3 spatialAA(int2 p,int2 size,float exposure){
    float3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+int2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+int2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+int2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+int2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    float2 tangent=float2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    float3 a=mappedBilinear(float2(p)-tangent*0.65,size,exposure);
    float3 b=mappedBilinear(float2(p)+tangent*0.65,size,exposure);
    float3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return lerp(center,candidate,strength);
}

float3 bloomBright(int2 p,int2 size,float exposure){
    float3 c=max(sceneHdr.Load(int3(clamp(p,int2(0,0),size-int2(1,1)),0)).rgb,float3(0,0,0))*exposure;
    float l=max(c.r,max(c.g,c.b));
    // Soft knee around exposed HDR brightness 1.0; no negative radiance.
    float soft=clamp(l-0.5,0.0,1.0);
    float contribution=max(l-1.0,soft*soft*0.25)/max(l,1.e-5);
    return c*contribution;
}
float3 bloomGather(int2 p,int2 size,float exposure){
    // Bounded 17-tap, two-ring optical glare approximation. Scale radii
    // with resolution so the screen-space extent remains consistent.
    int a=max(1,int(float(size.y)/270.0+0.5)),b=a*3;
    float3 sum=bloomBright(p,size,exposure)*0.12;
    sum+=(bloomBright(p+int2(a,0),size,exposure)+bloomBright(p+int2(-a,0),size,exposure)+bloomBright(p+int2(0,a),size,exposure)+bloomBright(p+int2(0,-a),size,exposure))*0.09;
    sum+=(bloomBright(p+int2(a,a),size,exposure)+bloomBright(p+int2(-a,a),size,exposure)+bloomBright(p+int2(a,-a),size,exposure)+bloomBright(p+int2(-a,-a),size,exposure))*0.05;
    sum+=(bloomBright(p+int2(b,0),size,exposure)+bloomBright(p+int2(-b,0),size,exposure)+bloomBright(p+int2(0,b),size,exposure)+bloomBright(p+int2(0,-b),size,exposure))*0.05;
    sum+=(bloomBright(p+int2(b,b),size,exposure)+bloomBright(p+int2(-b,b),size,exposure)+bloomBright(p+int2(b,-b),size,exposure)+bloomBright(p+int2(-b,-b),size,exposure))*0.03;
    return sum*0.08;
}
float3 filmicMap(float3 radiance){
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
float3 encodeDisplay(float3 c){
    c=clamp(c,0.0,1.0);
    float3 lo=12.92*c;
    float3 hi=1.055*pow(c,float3(1.0/2.4,1.0/2.4,1.0/2.4))-0.055;
    return float3(c.x<=0.0031308?lo.x:hi.x,c.y<=0.0031308?lo.y:hi.y,c.z<=0.0031308?lo.z:hi.z);
}
float4 PSMain(PixelInput input) : SV_TARGET {
    uint w,h;sceneHdr.GetDimensions(w,h);
    int2 p=int2(input.position.xy),size=int2(w,h);float exposure=max(input.color.r,0.00001);
    float3 base=max(sceneHdr.Load(int3(p,0)).rgb,float3(0,0,0))*exposure;
    float3 aa=spatialAA(p,size,exposure);
    float3 glare=filmicMap(base+bloomGather(p,size,exposure))-filmicMap(base);
    return float4(encodeDisplay(clamp(aa+glare,0.0,1.0)),1.0);
}
)BH";
inline constexpr char kHdrSceneBloomPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D sceneHdr;

vec3 mappedAt(ivec2 p,ivec2 size,float exposure){
    vec3 radiance=max(texelFetch(sceneHdr,clamp(p,ivec2(0,0),size-ivec2(1,1)),0).rgb,vec3(0,0,0))*exposure;
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
float perceptualLuma(vec3 c){return sqrt(max(dot(c,vec3(0.2126,0.7152,0.0722)),0.0));}
vec3 mappedBilinear(vec2 p,ivec2 size,float exposure){
    ivec2 i=ivec2(floor(p));vec2 f=p-vec2(i);
    vec3 a=mix(mappedAt(i,size,exposure),mappedAt(i+ivec2(1,0),size,exposure),f.x);
    vec3 b=mix(mappedAt(i+ivec2(0,1),size,exposure),mappedAt(i+ivec2(1,1),size,exposure),f.x);
    return mix(a,b,f.y);
}
vec3 spatialAA(ivec2 p,ivec2 size,float exposure){
    vec3 center=mappedAt(p,size,exposure);
    float m=perceptualLuma(center);
    float nw=perceptualLuma(mappedAt(p+ivec2(-1,-1),size,exposure));
    float ne=perceptualLuma(mappedAt(p+ivec2(1,-1),size,exposure));
    float sw=perceptualLuma(mappedAt(p+ivec2(-1,1),size,exposure));
    float se=perceptualLuma(mappedAt(p+ivec2(1,1),size,exposure));
    float lo=min(m,min(min(nw,ne),min(sw,se)));
    float hi=max(m,max(max(nw,ne),max(sw,se)));
    float contrast=hi-lo;
    if(contrast<max(0.035,hi*0.12))return center;
    vec2 tangent=vec2((sw+se)-(nw+ne),(nw+sw)-(ne+se));
    float magnitude=max(abs(tangent.x),abs(tangent.y));
    if(magnitude<1.e-5)return center;
    // The local gradient determines the edge tangent. Limit the footprint
    // to avoid erasing narrow features and monitor text.
    tangent=tangent/magnitude;
    vec3 a=mappedBilinear(vec2(p)-tangent*0.65,size,exposure);
    vec3 b=mappedBilinear(vec2(p)+tangent*0.65,size,exposure);
    vec3 candidate=(a+b)*0.5;
    float l=perceptualLuma(candidate);
    if(l<lo||l>hi)return center;
    // Isolated and conflicting gradients indicate fine detail, not a
    // coherent silhouette. Preserve those features instead of smearing them.
    float coherence=magnitude/max(2.0*contrast,1.e-6);
    float strength=min(0.75,contrast/max(hi,0.035))*smoothstep(0.60,0.95,coherence);
    return mix(center,candidate,strength);
}

vec3 bloomBright(ivec2 p,ivec2 size,float exposure){
    vec3 c=max(texelFetch(sceneHdr,clamp(p,ivec2(0,0),size-ivec2(1,1)),0).rgb,vec3(0,0,0))*exposure;
    float l=max(c.r,max(c.g,c.b));
    // Soft knee around exposed HDR brightness 1.0; no negative radiance.
    float soft=clamp(l-0.5,0.0,1.0);
    float contribution=max(l-1.0,soft*soft*0.25)/max(l,1.e-5);
    return c*contribution;
}
vec3 bloomGather(ivec2 p,ivec2 size,float exposure){
    // Bounded 17-tap, two-ring optical glare approximation. Scale radii
    // with resolution so the screen-space extent remains consistent.
    int a=max(1,int(float(size.y)/270.0+0.5)),b=a*3;
    vec3 sum=bloomBright(p,size,exposure)*0.12;
    sum+=(bloomBright(p+ivec2(a,0),size,exposure)+bloomBright(p+ivec2(-a,0),size,exposure)+bloomBright(p+ivec2(0,a),size,exposure)+bloomBright(p+ivec2(0,-a),size,exposure))*0.09;
    sum+=(bloomBright(p+ivec2(a,a),size,exposure)+bloomBright(p+ivec2(-a,a),size,exposure)+bloomBright(p+ivec2(a,-a),size,exposure)+bloomBright(p+ivec2(-a,-a),size,exposure))*0.05;
    sum+=(bloomBright(p+ivec2(b,0),size,exposure)+bloomBright(p+ivec2(-b,0),size,exposure)+bloomBright(p+ivec2(0,b),size,exposure)+bloomBright(p+ivec2(0,-b),size,exposure))*0.05;
    sum+=(bloomBright(p+ivec2(b,b),size,exposure)+bloomBright(p+ivec2(-b,b),size,exposure)+bloomBright(p+ivec2(b,-b),size,exposure)+bloomBright(p+ivec2(-b,-b),size,exposure))*0.03;
    return sum*0.08;
}
vec3 filmicMap(vec3 radiance){
    return clamp((radiance*(2.51*radiance+0.03))/(radiance*(2.43*radiance+0.59)+0.14),0.0,1.0);
}
vec3 encodeDisplay(vec3 c){
    c=clamp(c,0.0,1.0);
    vec3 lo=12.92*c;
    vec3 hi=1.055*pow(c,vec3(1.0/2.4,1.0/2.4,1.0/2.4))-0.055;
    return vec3(c.x<=0.0031308?lo.x:hi.x,c.y<=0.0031308?lo.y:hi.y,c.z<=0.0031308?lo.z:hi.z);
}
void main(){
    ivec2 p=ivec2(gl_FragCoord.xy),size=textureSize(sceneHdr,0);float exposure=max(fragColor.r,0.00001);
    vec3 base=max(texelFetch(sceneHdr,p,0).rgb,vec3(0,0,0))*exposure;
    vec3 aa=spatialAA(p,size,exposure);
    vec3 glare=filmicMap(base+bloomGather(p,size,exposure))-filmicMap(base);
    outColor=vec4(encodeDisplay(clamp(aa+glare,0.0,1.0)),1.0);
}
)BH";
// H3.6B-005: the first native HDR+depth weather shader. Explicitly a
// constant-source, homogeneous fog reference, NOT production volumetric fog.
// Resource layout: t3=HDR, b5=fog params, t7=forward-Z D32 sampled as float.
// The CPU oracle must agree before any opt-in renderer integration.
inline constexpr char kWeatherDualHdrDepthPixelHlsl[] = R"BH(
struct PixelInput { float4 position : SV_POSITION; float3 color : COLOR; };
Texture2D<float4> sceneHdr : register(t3);
SamplerState sceneSampler : register(s3);
Texture2D<float> sceneDepth : register(t7);
SamplerState depthSampler : register(s7);
cbuffer WeatherParams : register(b5) {
    float4 fogDistance; // density, near, far, start
    float4 fogSource;   // RGB radiance, max integration distance
};
float4 PSMain(PixelInput input) : SV_TARGET {
    float2 uv = float2(0.5,0.5); // fixed center ray: deterministic GPU proof
    float3 hdr = sceneHdr.SampleLevel(sceneSampler,uv,0).rgb;
    float z = sceneDepth.SampleLevel(depthSampler,uv,0);
    float nearZ=fogDistance.y, farZ=fogDistance.z;
    float axial = (nearZ * farZ) / max(farZ - z*(farZ-nearZ),1.e-6);
    float path = min(axial,fogSource.w);
    float opticalDepth = max(fogDistance.x,0.0)*max(path-fogDistance.w,0.0);
    float T=exp(-opticalDepth);
    return float4(T*hdr + (1.0-T)*fogSource.rgb,1.0);
}
)BH";
inline constexpr char kWeatherDualHdrDepthPixelGlsl[] = R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D sceneHdr;
layout(set=0,binding=7) uniform sampler2D sceneDepth;
layout(set=0,binding=5,std140) uniform WeatherParams {
    vec4 fogDistance; // density, near, far, start
    vec4 fogSource;   // RGB radiance, max integration distance
} weather;
void main() {
    vec2 uv=vec2(0.5);
    vec3 hdr=textureLod(sceneHdr,uv,0.0).rgb;
    float z=textureLod(sceneDepth,uv,0.0).r;
    float n=weather.fogDistance.y;
    float f=weather.fogDistance.z;
    float axial=(n*f)/max(f-z*(f-n),1.e-6);
    float path=min(axial,weather.fogSource.w);
    float tau=max(weather.fogDistance.x,0.0) *
              max(path-weather.fogDistance.w,0.0);
    float T=exp(-tau);
    outColor=vec4(T*hdr+(1.0-T)*weather.fogSource.rgb,1.0);
}
)BH";
} // namespace black::horizon::shaders
