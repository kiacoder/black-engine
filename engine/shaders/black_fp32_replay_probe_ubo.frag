#version 450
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
