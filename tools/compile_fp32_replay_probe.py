"""Compile the standalone FP32 replay diagnostic; no production shader changes."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_atmosphere_background_shader import SHADERS,find_tool,generated_header
p=argparse.ArgumentParser()
g=p.add_mutually_exclusive_group(required=True)
g.add_argument("--write",action="store_true")
g.add_argument("--check",action="store_true")
args=p.parse_args()
stem="black_fp32_replay_probe"
src=(SHADERS/(stem+".comp")).read_text(encoding="utf-8")
# Derive the graphics stage from the same arithmetic body. Input words are
# encoded as RGBA8 bytes; output words as exact integer RGBA16F channels.
frag=src.replace("layout(local_size_x=64) in;", "layout(location=0) in vec3 fragColor;\nlayout(location=0) out vec4 outColor;")
frag=frag.replace("layout(std430,set=0,binding=0) readonly buffer Inputs { uint inputWords[]; };",
    """layout(set=0,binding=0) uniform sampler2D inputTexture;
uint inputWord(uint k){
    uvec4 b=uvec4(round(texelFetch(inputTexture,ivec2(int(k%768u),int(k/768u)),0)*255.0));
    return b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
}""")
frag=frag.replace("layout(std430,set=0,binding=1) writeonly buffer Results { uint resultWords[]; };","")
frag=frag.replace("uint i=gl_GlobalInvocationID.x, k=i*12u, o=i*32u;",
    "uvec2 pixel=uvec2(gl_FragCoord.xy); uint i=pixel.y*64u+pixel.x/32u, k=i*12u, o=i*32u; uint selected=pixel.x%32u; uint word=0u;")
import re
frag,n=re.subn(r"inputWords\[(.*?)\]",r"inputWord(\1)",frag)
assert n==13,n
frag,n=re.subn(r"resultWords\[o\+(.*?)\]=(.*?);",r"if(selected==\1)word=\2;",frag)
assert n==21,n
frag=frag[:frag.rindex("}")]+"""    outColor=vec4(uvec4(word,word>>8u,word>>16u,word>>24u)&255u);
}
"""
# Preserve the simple control. The UBO mode replaces only shared inputs;
# both the actual arithmetic and echo path read the same descriptor words.
ubo=frag.replace("uint inputWord(uint k){", """layout(std140,set=0,binding=5) uniform SharedInputs {
    uvec4 sunScale;
    uvec4 betaAndFlags;
} sharedInputs;
uint inputWord(uint k){
    uint field=k%12u;
    if(field>=3u&&field<=5u)return sharedInputs.sunScale[field-3u];
    if(field==7u)return sharedInputs.sunScale.w;
    if(field>=8u&&field<=10u)return sharedInputs.betaAndFlags[field-8u];""")
assert ubo!=frag
# The nested variant preserves the first 24 words and replaces the final
# eight with transport outputs from variable-length nested integration.
nested=ubo
start=nested.index("    if(selected==24u)")
end=nested.index("    outColor=",start)
nested=nested[:start]+"""    if(selected>=24u){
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
"""+nested[end:]
# Exact aerial descriptor topology: three separate UBOs and four textures.
multi=nested.replace("layout(set=0,binding=0) uniform sampler2D inputTexture;",
    """layout(set=0,binding=3) uniform sampler2D inputTexture;
layout(set=0,binding=7) uniform sampler2D depthInput;
layout(set=0,binding=11) uniform sampler2D transInput;
layout(set=0,binding=12) uniform sampler2D multiInput;""")
start=multi.index("layout(std140,set=0,binding=5)")
end=multi.index("void main()",start)
multi=multi[:start]+"""layout(std140,set=0,binding=5) uniform CameraInputs {uvec4 cameraScale;} cameraInputs;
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
"""+multi[end:]
# Solar layout consumer: both GPU-written storage buffers affect input
# values, and therefore transport. Texture inputs still participate.
dependency=multi.replace("uint inputWord(uint k){", """layout(std430,set=0,binding=14) readonly buffer SolarX {uint deltaX[];};
layout(std430,set=0,binding=15) readonly buffer SolarY {uint deltaY[];};
uint inputWord(uint k){""")
anchor="    return b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);"
assert dependency.count(anchor)==1
dependency=dependency.replace(anchor,"""    uint raw=b.x|(b.y<<8u)|(b.z<<16u)|(b.w<<24u);
    if(field==0u)return floatBitsToUint(uintBitsToFloat(raw)+0.5*uintBitsToFloat(deltaX[k/12u]));
    if(field==1u)return floatBitsToUint(uintBitsToFloat(raw)+0.5*uintBitsToFloat(deltaY[k/12u]));
    return raw;""")
producer="""#version 450
layout(local_size_x=64) in;
layout(std430,set=0,binding=0) readonly buffer Input {uint words[];};
layout(std430,set=0,binding=1) writeonly buffer OutputX {uint x[];};
layout(std430,set=0,binding=2) writeonly buffer OutputY {uint y[];};
void main(){
    uint i=gl_GlobalInvocationID.x;
    x[i]=floatBitsToUint(2.0*uintBitsToFloat(words[2u*i]));
    y[i]=floatBitsToUint(2.0*uintBitsToFloat(words[2u*i+1u]));
}
"""
outputs={}
header='#pragma once\nnamespace black::horizon::shaders {\n'
for suffix,stage,source,symbol in (("comp","comp",src,"kFp32ReplayProbeGlsl"),("frag","frag",frag,"kFp32ReplayFragmentGlsl"),
        ("ubo_frag","frag",ubo,"kFp32ReplayUboGlsl"),("nested_frag","frag",nested,"kFp32ReplayNestedGlsl"),("multi_frag","frag",multi,"kFp32ReplayMultiGlsl"),("dependency_frag","frag",dependency,"kFp32ReplayDependencyGlsl"),("producer_comp","comp",producer,"kFp32ReplayProducerGlsl")):
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/("probe."+stage);b=Path(tmp)/"probe.spv"
        a.write_text(source,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage="+stage,str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    header+='inline constexpr char '+symbol+'[]=R"BH('+source+')BH";\n'
    outputs[SHADERS/(stem+"_"+suffix+".spv")]=data
    outputs[SHADERS/"generated"/(stem+"_"+suffix+".h")]=generated_header(data).encode()
    if stage=="frag":outputs[SHADERS/(stem+("."+stage if suffix==stage else "_"+suffix.removesuffix("_frag")+".frag"))]=source.encode()
outputs[SHADERS/(stem+"_sources.h")]=(header+'}\n').encode()
for path,value in outputs.items():
    if args.write:path.write_bytes(value)
    elif not output_matches(path,value):raise SystemExit("Stale FP32 replay probe: "+str(path))
print("FP32 compute and fragment replay probes synchronized")
