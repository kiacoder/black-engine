#pragma once
namespace black::horizon::shaders {
inline constexpr char kFp32ReplayProbeGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Inputs { uint inputWords[]; };
layout(std430,set=0,binding=1) writeonly buffer Results { uint resultWords[]; };
void main(){
    uint i=gl_GlobalInvocationID.x, k=i*12u, o=i*32u;
    vec3 v=vec3(uintBitsToFloat(inputWords[k]),uintBitsToFloat(inputWords[k+1u]),uintBitsToFloat(inputWords[k+2u]));
    vec3 sun=vec3(uintBitsToFloat(inputWords[k+3u]),uintBitsToFloat(inputWords[k+4u]),uintBitsToFloat(inputWords[k+5u]));
    float alt=uintBitsToFloat(inputWords[k+6u]),scale=uintBitsToFloat(inputWords[k+7u]);
    vec3 beta=vec3(uintBitsToFloat(inputWords[k+8u]),uintBitsToFloat(inputWords[k+9u]),uintBitsToFloat(inputWords[k+10u]));
    float t=uintBitsToFloat(inputWords[k+11u]);
    for(uint j=0u;j<12u;++j)resultWords[o+j]=inputWords[k+j];
    vec3 n=normalize(v),s=normalize(sun);
    float d=dot(v,v), inv=inversesqrt(d), e=exp(-alt/scale);
    vec3 r=beta*e;
    precise float pd=(v.x*v.x+v.y*v.y)+v.z*v.z;
    precise float pi=inversesqrt(pd);
    precise vec3 pn=v*pi;
    precise float pe=exp(-alt/scale);
    precise vec3 pr=beta*pe;
    // Distinguish fused and non-contracted arithmetic on runtime operands.
    precise float nonfused=v.x*t+v.y;
    resultWords[o+12u]=floatBitsToUint(n.x);
    resultWords[o+13u]=floatBitsToUint(n.y);
    resultWords[o+14u]=floatBitsToUint(n.z);
    resultWords[o+15u]=floatBitsToUint(s.x);
    resultWords[o+16u]=floatBitsToUint(s.y);
    resultWords[o+17u]=floatBitsToUint(s.z);
    resultWords[o+18u]=floatBitsToUint(d);
    resultWords[o+19u]=floatBitsToUint(inv);
    resultWords[o+20u]=floatBitsToUint(e);
    resultWords[o+21u]=floatBitsToUint(r.x);
    resultWords[o+22u]=floatBitsToUint(r.y);
    resultWords[o+23u]=floatBitsToUint(r.z);
    resultWords[o+24u]=floatBitsToUint(pn.x);
    resultWords[o+25u]=floatBitsToUint(pn.y);
    resultWords[o+26u]=floatBitsToUint(pn.z);
    resultWords[o+27u]=floatBitsToUint(pr.x);
    resultWords[o+28u]=floatBitsToUint(pr.y);
    resultWords[o+29u]=floatBitsToUint(pr.z);
    resultWords[o+30u]=floatBitsToUint(v.x*t+v.y);
    resultWords[o+31u]=floatBitsToUint(nonfused);
}
)BH";
inline constexpr char kFp32ReplayFragmentGlsl[]=R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D inputTexture;
uint inputWord(uint k){
    uvec4 b=uvec4(round(texelFetch(inputTexture,ivec2(int(k%768u),int(k/768u)),0)*255.0));
    return b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
}

void main(){
    uvec2 pixel=uvec2(gl_FragCoord.xy); uint i=pixel.y*64u+pixel.x/32u, k=i*12u, o=i*32u; uint selected=pixel.x%32u; uint word=0u;
    vec3 v=vec3(uintBitsToFloat(inputWord(k)),uintBitsToFloat(inputWord(k+1u)),uintBitsToFloat(inputWord(k+2u)));
    vec3 sun=vec3(uintBitsToFloat(inputWord(k+3u)),uintBitsToFloat(inputWord(k+4u)),uintBitsToFloat(inputWord(k+5u)));
    float alt=uintBitsToFloat(inputWord(k+6u)),scale=uintBitsToFloat(inputWord(k+7u));
    vec3 beta=vec3(uintBitsToFloat(inputWord(k+8u)),uintBitsToFloat(inputWord(k+9u)),uintBitsToFloat(inputWord(k+10u)));
    float t=uintBitsToFloat(inputWord(k+11u));
    for(uint j=0u;j<12u;++j)if(selected==j)word=inputWord(k+j);
    vec3 n=normalize(v),s=normalize(sun);
    float d=dot(v,v), inv=inversesqrt(d), e=exp(-alt/scale);
    vec3 r=beta*e;
    precise float pd=(v.x*v.x+v.y*v.y)+v.z*v.z;
    precise float pi=inversesqrt(pd);
    precise vec3 pn=v*pi;
    precise float pe=exp(-alt/scale);
    precise vec3 pr=beta*pe;
    // Distinguish fused and non-contracted arithmetic on runtime operands.
    precise float nonfused=v.x*t+v.y;
    if(selected==12u)word=floatBitsToUint(n.x);
    if(selected==13u)word=floatBitsToUint(n.y);
    if(selected==14u)word=floatBitsToUint(n.z);
    if(selected==15u)word=floatBitsToUint(s.x);
    if(selected==16u)word=floatBitsToUint(s.y);
    if(selected==17u)word=floatBitsToUint(s.z);
    if(selected==18u)word=floatBitsToUint(d);
    if(selected==19u)word=floatBitsToUint(inv);
    if(selected==20u)word=floatBitsToUint(e);
    if(selected==21u)word=floatBitsToUint(r.x);
    if(selected==22u)word=floatBitsToUint(r.y);
    if(selected==23u)word=floatBitsToUint(r.z);
    if(selected==24u)word=floatBitsToUint(pn.x);
    if(selected==25u)word=floatBitsToUint(pn.y);
    if(selected==26u)word=floatBitsToUint(pn.z);
    if(selected==27u)word=floatBitsToUint(pr.x);
    if(selected==28u)word=floatBitsToUint(pr.y);
    if(selected==29u)word=floatBitsToUint(pr.z);
    if(selected==30u)word=floatBitsToUint(v.x*t+v.y);
    if(selected==31u)word=floatBitsToUint(nonfused);
    outColor=vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
)BH";
inline constexpr char kFp32ReplayUboGlsl[]=R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D inputTexture;
layout(std140,set=0,binding=5) uniform SharedInputs {
    uvec4 sunScale;
    uvec4 betaAndFlags;
} sharedInputs;
uint inputWord(uint k){
    uint field=k%12u;
    if(field>=3u&&field<=5u)return sharedInputs.sunScale[field-3u];
    if(field==7u)return sharedInputs.sunScale.w;
    if(field>=8u&&field<=10u)return sharedInputs.betaAndFlags[field-8u];
    uvec4 b=uvec4(round(texelFetch(inputTexture,ivec2(int(k%768u),int(k/768u)),0)*255.0));
    return b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
}

void main(){
    uvec2 pixel=uvec2(gl_FragCoord.xy); uint i=pixel.y*64u+pixel.x/32u, k=i*12u, o=i*32u; uint selected=pixel.x%32u; uint word=0u;
    vec3 v=vec3(uintBitsToFloat(inputWord(k)),uintBitsToFloat(inputWord(k+1u)),uintBitsToFloat(inputWord(k+2u)));
    vec3 sun=vec3(uintBitsToFloat(inputWord(k+3u)),uintBitsToFloat(inputWord(k+4u)),uintBitsToFloat(inputWord(k+5u)));
    float alt=uintBitsToFloat(inputWord(k+6u)),scale=uintBitsToFloat(inputWord(k+7u));
    vec3 beta=vec3(uintBitsToFloat(inputWord(k+8u)),uintBitsToFloat(inputWord(k+9u)),uintBitsToFloat(inputWord(k+10u)));
    float t=uintBitsToFloat(inputWord(k+11u));
    for(uint j=0u;j<12u;++j)if(selected==j)word=inputWord(k+j);
    vec3 n=normalize(v),s=normalize(sun);
    float d=dot(v,v), inv=inversesqrt(d), e=exp(-alt/scale);
    vec3 r=beta*e;
    precise float pd=(v.x*v.x+v.y*v.y)+v.z*v.z;
    precise float pi=inversesqrt(pd);
    precise vec3 pn=v*pi;
    precise float pe=exp(-alt/scale);
    precise vec3 pr=beta*pe;
    // Distinguish fused and non-contracted arithmetic on runtime operands.
    precise float nonfused=v.x*t+v.y;
    if(selected==12u)word=floatBitsToUint(n.x);
    if(selected==13u)word=floatBitsToUint(n.y);
    if(selected==14u)word=floatBitsToUint(n.z);
    if(selected==15u)word=floatBitsToUint(s.x);
    if(selected==16u)word=floatBitsToUint(s.y);
    if(selected==17u)word=floatBitsToUint(s.z);
    if(selected==18u)word=floatBitsToUint(d);
    if(selected==19u)word=floatBitsToUint(inv);
    if(selected==20u)word=floatBitsToUint(e);
    if(selected==21u)word=floatBitsToUint(r.x);
    if(selected==22u)word=floatBitsToUint(r.y);
    if(selected==23u)word=floatBitsToUint(r.z);
    if(selected==24u)word=floatBitsToUint(pn.x);
    if(selected==25u)word=floatBitsToUint(pn.y);
    if(selected==26u)word=floatBitsToUint(pn.z);
    if(selected==27u)word=floatBitsToUint(pr.x);
    if(selected==28u)word=floatBitsToUint(pr.y);
    if(selected==29u)word=floatBitsToUint(pr.z);
    if(selected==30u)word=floatBitsToUint(v.x*t+v.y);
    if(selected==31u)word=floatBitsToUint(nonfused);
    outColor=vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
)BH";
inline constexpr char kFp32ReplayNestedGlsl[]=R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D inputTexture;
layout(std140,set=0,binding=5) uniform SharedInputs {
    uvec4 sunScale;
    uvec4 betaAndFlags;
} sharedInputs;
uint inputWord(uint k){
    uint field=k%12u;
    if(field>=3u&&field<=5u)return sharedInputs.sunScale[field-3u];
    if(field==7u)return sharedInputs.sunScale.w;
    if(field>=8u&&field<=10u)return sharedInputs.betaAndFlags[field-8u];
    uvec4 b=uvec4(round(texelFetch(inputTexture,ivec2(int(k%768u),int(k/768u)),0)*255.0));
    return b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
}

void main(){
    uvec2 pixel=uvec2(gl_FragCoord.xy); uint i=pixel.y*64u+pixel.x/32u, k=i*12u, o=i*32u; uint selected=pixel.x%32u; uint word=0u;
    vec3 v=vec3(uintBitsToFloat(inputWord(k)),uintBitsToFloat(inputWord(k+1u)),uintBitsToFloat(inputWord(k+2u)));
    vec3 sun=vec3(uintBitsToFloat(inputWord(k+3u)),uintBitsToFloat(inputWord(k+4u)),uintBitsToFloat(inputWord(k+5u)));
    float alt=uintBitsToFloat(inputWord(k+6u)),scale=uintBitsToFloat(inputWord(k+7u));
    vec3 beta=vec3(uintBitsToFloat(inputWord(k+8u)),uintBitsToFloat(inputWord(k+9u)),uintBitsToFloat(inputWord(k+10u)));
    float t=uintBitsToFloat(inputWord(k+11u));
    for(uint j=0u;j<12u;++j)if(selected==j)word=inputWord(k+j);
    vec3 n=normalize(v),s=normalize(sun);
    float d=dot(v,v), inv=inversesqrt(d), e=exp(-alt/scale);
    vec3 r=beta*e;
    precise float pd=(v.x*v.x+v.y*v.y)+v.z*v.z;
    precise float pi=inversesqrt(pd);
    precise vec3 pn=v*pi;
    precise float pe=exp(-alt/scale);
    precise vec3 pr=beta*pe;
    // Distinguish fused and non-contracted arithmetic on runtime operands.
    precise float nonfused=v.x*t+v.y;
    if(selected==12u)word=floatBitsToUint(n.x);
    if(selected==13u)word=floatBitsToUint(n.y);
    if(selected==14u)word=floatBitsToUint(n.z);
    if(selected==15u)word=floatBitsToUint(s.x);
    if(selected==16u)word=floatBitsToUint(s.y);
    if(selected==17u)word=floatBitsToUint(s.z);
    if(selected==18u)word=floatBitsToUint(d);
    if(selected==19u)word=floatBitsToUint(inv);
    if(selected==20u)word=floatBitsToUint(e);
    if(selected==21u)word=floatBitsToUint(r.x);
    if(selected==22u)word=floatBitsToUint(r.y);
    if(selected==23u)word=floatBitsToUint(r.z);
    if(selected>=24u){
        vec3 transmission=vec3(1.0),scatter=vec3(0.0);
        float optical=0.0;
        uint steps=0u;
        uint count=32u+(i%33u);
        for(uint j=0u;j<count;++j){
            float h=max(0.0,alt+float(j)*125.0*n.y);
            vec3 density=beta*exp(-h/scale);
            float shadow=0.0;
            uint lightSteps=4u+(i+j)%9u;
            for(uint q=0u;q<lightSteps;++q){
                float sh=max(0.0,h+float(q)*250.0*s.y);
                shadow+=exp(-sh/scale)*0.001;
            }
            float ds=125.0+float(j%3u);
            vec3 tau=density*ds;
            vec3 segment=exp(-tau);
            scatter+=transmission*density*ds*exp(-shadow)*(1.0+dot(n,s)*dot(n,s));
            transmission*=segment;
            optical+=shadow;
            ++steps;
        }
        if(selected==24u)word=floatBitsToUint(transmission.x);
        if(selected==25u)word=floatBitsToUint(transmission.y);
        if(selected==26u)word=floatBitsToUint(transmission.z);
        if(selected==27u)word=floatBitsToUint(scatter.x);
        if(selected==28u)word=floatBitsToUint(scatter.y);
        if(selected==29u)word=floatBitsToUint(scatter.z);
        if(selected==30u)word=floatBitsToUint(optical);
        if(selected==31u)word=floatBitsToUint(float(steps));
    }
    outColor=vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
)BH";
inline constexpr char kFp32ReplayMultiGlsl[]=R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D inputTexture;
layout(set=0,binding=7) uniform sampler2D depthInput;
layout(set=0,binding=11) uniform sampler2D transInput;
layout(set=0,binding=12) uniform sampler2D multiInput;
layout(std140,set=0,binding=5) uniform CameraInputs {uvec4 cameraScale;} cameraInputs;
layout(std140,set=0,binding=9) uniform SunInputs {uvec4 sun;} sunInputs;
layout(std140,set=0,binding=10) uniform AtmosphereInputs {uvec4 beta;} atmosphereInputs;
uint inputWord(uint k){
    uint field=k%12u;
    if(field>=3u&&field<=5u)return sunInputs.sun[field-3u];
    if(field==7u)return cameraInputs.cameraScale.x;
    if(field>=8u&&field<=10u)return atmosphereInputs.beta[field-8u];
    ivec2 p=ivec2(int(k%768u),int(k/768u));
    vec4 texel=field==6u?texelFetch(depthInput,p,0):
        field==11u?texelFetch(transInput,p,0):
        field==2u?texelFetch(multiInput,p,0):texelFetch(inputTexture,p,0);
    uvec4 b=uvec4(round(texel*255.0));
    return b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
}
void main(){
    uvec2 pixel=uvec2(gl_FragCoord.xy); uint i=pixel.y*64u+pixel.x/32u, k=i*12u, o=i*32u; uint selected=pixel.x%32u; uint word=0u;
    vec3 v=vec3(uintBitsToFloat(inputWord(k)),uintBitsToFloat(inputWord(k+1u)),uintBitsToFloat(inputWord(k+2u)));
    vec3 sun=vec3(uintBitsToFloat(inputWord(k+3u)),uintBitsToFloat(inputWord(k+4u)),uintBitsToFloat(inputWord(k+5u)));
    float alt=uintBitsToFloat(inputWord(k+6u)),scale=uintBitsToFloat(inputWord(k+7u));
    vec3 beta=vec3(uintBitsToFloat(inputWord(k+8u)),uintBitsToFloat(inputWord(k+9u)),uintBitsToFloat(inputWord(k+10u)));
    float t=uintBitsToFloat(inputWord(k+11u));
    for(uint j=0u;j<12u;++j)if(selected==j)word=inputWord(k+j);
    vec3 n=normalize(v),s=normalize(sun);
    float d=dot(v,v), inv=inversesqrt(d), e=exp(-alt/scale);
    vec3 r=beta*e;
    precise float pd=(v.x*v.x+v.y*v.y)+v.z*v.z;
    precise float pi=inversesqrt(pd);
    precise vec3 pn=v*pi;
    precise float pe=exp(-alt/scale);
    precise vec3 pr=beta*pe;
    // Distinguish fused and non-contracted arithmetic on runtime operands.
    precise float nonfused=v.x*t+v.y;
    if(selected==12u)word=floatBitsToUint(n.x);
    if(selected==13u)word=floatBitsToUint(n.y);
    if(selected==14u)word=floatBitsToUint(n.z);
    if(selected==15u)word=floatBitsToUint(s.x);
    if(selected==16u)word=floatBitsToUint(s.y);
    if(selected==17u)word=floatBitsToUint(s.z);
    if(selected==18u)word=floatBitsToUint(d);
    if(selected==19u)word=floatBitsToUint(inv);
    if(selected==20u)word=floatBitsToUint(e);
    if(selected==21u)word=floatBitsToUint(r.x);
    if(selected==22u)word=floatBitsToUint(r.y);
    if(selected==23u)word=floatBitsToUint(r.z);
    if(selected>=24u){
        vec3 transmission=vec3(1.0),scatter=vec3(0.0);
        float optical=0.0;
        uint steps=0u;
        uint count=32u+(i%33u);
        for(uint j=0u;j<count;++j){
            float h=max(0.0,alt+float(j)*125.0*n.y);
            vec3 density=beta*exp(-h/scale);
            float shadow=0.0;
            uint lightSteps=4u+(i+j)%9u;
            for(uint q=0u;q<lightSteps;++q){
                float sh=max(0.0,h+float(q)*250.0*s.y);
                shadow+=exp(-sh/scale)*0.001;
            }
            float ds=125.0+float(j%3u);
            vec3 tau=density*ds;
            vec3 segment=exp(-tau);
            scatter+=transmission*density*ds*exp(-shadow)*(1.0+dot(n,s)*dot(n,s));
            transmission*=segment;
            optical+=shadow;
            ++steps;
        }
        if(selected==24u)word=floatBitsToUint(transmission.x);
        if(selected==25u)word=floatBitsToUint(transmission.y);
        if(selected==26u)word=floatBitsToUint(transmission.z);
        if(selected==27u)word=floatBitsToUint(scatter.x);
        if(selected==28u)word=floatBitsToUint(scatter.y);
        if(selected==29u)word=floatBitsToUint(scatter.z);
        if(selected==30u)word=floatBitsToUint(optical);
        if(selected==31u)word=floatBitsToUint(float(steps));
    }
    outColor=vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
)BH";
inline constexpr char kFp32ReplayDependencyGlsl[]=R"BH(#version 450
layout(location=0) in vec3 fragColor;
layout(location=0) out vec4 outColor;
layout(set=0,binding=3) uniform sampler2D inputTexture;
layout(set=0,binding=7) uniform sampler2D depthInput;
layout(set=0,binding=11) uniform sampler2D transInput;
layout(set=0,binding=12) uniform sampler2D multiInput;
layout(std140,set=0,binding=5) uniform CameraInputs {uvec4 cameraScale;} cameraInputs;
layout(std140,set=0,binding=9) uniform SunInputs {uvec4 sun;} sunInputs;
layout(std140,set=0,binding=10) uniform AtmosphereInputs {uvec4 beta;} atmosphereInputs;
layout(std430,set=0,binding=14) readonly buffer SolarX {uint deltaX[];};
layout(std430,set=0,binding=15) readonly buffer SolarY {uint deltaY[];};
uint inputWord(uint k){
    uint field=k%12u;
    if(field>=3u&&field<=5u)return sunInputs.sun[field-3u];
    if(field==7u)return cameraInputs.cameraScale.x;
    if(field>=8u&&field<=10u)return atmosphereInputs.beta[field-8u];
    ivec2 p=ivec2(int(k%768u),int(k/768u));
    vec4 texel=field==6u?texelFetch(depthInput,p,0):
        field==11u?texelFetch(transInput,p,0):
        field==2u?texelFetch(multiInput,p,0):texelFetch(inputTexture,p,0);
    uvec4 b=uvec4(round(texel*255.0));
    uint raw=b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
    if(field==0u)return floatBitsToUint(uintBitsToFloat(raw)+0.5*uintBitsToFloat(deltaX[k/12u]));
    if(field==1u)return floatBitsToUint(uintBitsToFloat(raw)+0.5*uintBitsToFloat(deltaY[k/12u]));
    return raw;
}
void main(){
    uvec2 pixel=uvec2(gl_FragCoord.xy); uint i=pixel.y*64u+pixel.x/32u, k=i*12u, o=i*32u; uint selected=pixel.x%32u; uint word=0u;
    vec3 v=vec3(uintBitsToFloat(inputWord(k)),uintBitsToFloat(inputWord(k+1u)),uintBitsToFloat(inputWord(k+2u)));
    vec3 sun=vec3(uintBitsToFloat(inputWord(k+3u)),uintBitsToFloat(inputWord(k+4u)),uintBitsToFloat(inputWord(k+5u)));
    float alt=uintBitsToFloat(inputWord(k+6u)),scale=uintBitsToFloat(inputWord(k+7u));
    vec3 beta=vec3(uintBitsToFloat(inputWord(k+8u)),uintBitsToFloat(inputWord(k+9u)),uintBitsToFloat(inputWord(k+10u)));
    float t=uintBitsToFloat(inputWord(k+11u));
    for(uint j=0u;j<12u;++j)if(selected==j)word=inputWord(k+j);
    vec3 n=normalize(v),s=normalize(sun);
    float d=dot(v,v), inv=inversesqrt(d), e=exp(-alt/scale);
    vec3 r=beta*e;
    precise float pd=(v.x*v.x+v.y*v.y)+v.z*v.z;
    precise float pi=inversesqrt(pd);
    precise vec3 pn=v*pi;
    precise float pe=exp(-alt/scale);
    precise vec3 pr=beta*pe;
    // Distinguish fused and non-contracted arithmetic on runtime operands.
    precise float nonfused=v.x*t+v.y;
    if(selected==12u)word=floatBitsToUint(n.x);
    if(selected==13u)word=floatBitsToUint(n.y);
    if(selected==14u)word=floatBitsToUint(n.z);
    if(selected==15u)word=floatBitsToUint(s.x);
    if(selected==16u)word=floatBitsToUint(s.y);
    if(selected==17u)word=floatBitsToUint(s.z);
    if(selected==18u)word=floatBitsToUint(d);
    if(selected==19u)word=floatBitsToUint(inv);
    if(selected==20u)word=floatBitsToUint(e);
    if(selected==21u)word=floatBitsToUint(r.x);
    if(selected==22u)word=floatBitsToUint(r.y);
    if(selected==23u)word=floatBitsToUint(r.z);
    if(selected>=24u){
        vec3 transmission=vec3(1.0),scatter=vec3(0.0);
        float optical=0.0;
        uint steps=0u;
        uint count=32u+(i%33u);
        for(uint j=0u;j<count;++j){
            float h=max(0.0,alt+float(j)*125.0*n.y);
            vec3 density=beta*exp(-h/scale);
            float shadow=0.0;
            uint lightSteps=4u+(i+j)%9u;
            for(uint q=0u;q<lightSteps;++q){
                float sh=max(0.0,h+float(q)*250.0*s.y);
                shadow+=exp(-sh/scale)*0.001;
            }
            float ds=125.0+float(j%3u);
            vec3 tau=density*ds;
            vec3 segment=exp(-tau);
            scatter+=transmission*density*ds*exp(-shadow)*(1.0+dot(n,s)*dot(n,s));
            transmission*=segment;
            optical+=shadow;
            ++steps;
        }
        if(selected==24u)word=floatBitsToUint(transmission.x);
        if(selected==25u)word=floatBitsToUint(transmission.y);
        if(selected==26u)word=floatBitsToUint(transmission.z);
        if(selected==27u)word=floatBitsToUint(scatter.x);
        if(selected==28u)word=floatBitsToUint(scatter.y);
        if(selected==29u)word=floatBitsToUint(scatter.z);
        if(selected==30u)word=floatBitsToUint(optical);
        if(selected==31u)word=floatBitsToUint(float(steps));
    }
    outColor=vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
)BH";
inline constexpr char kFp32ReplayProducerGlsl[]=R"BH(#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Input {uint words[];};
layout(std430,set=0,binding=1) writeonly buffer OutputX {uint x[];};
layout(std430,set=0,binding=2) writeonly buffer OutputY {uint y[];};
void main(){
    uint i=gl_GlobalInvocationID.x;
    x[i]=floatBitsToUint(2.0*uintBitsToFloat(words[2u*i]));
    y[i]=floatBitsToUint(2.0*uintBitsToFloat(words[2u*i+1u]));
}
)BH";
}
