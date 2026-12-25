"""Generate a full-quality planetary-only shader from the canonical weather source."""
from __future__ import annotations
from shaders.spirv_artifacts import output_matches
import argparse
import pathlib
import re
import subprocess
import tempfile
from compile_weather_per_pixel_shader import SHADERS, SOURCE, tool, header

NAME="black_horizon_planetary_reference"
OUT=SHADERS/(NAME+"_sources.h")
FRAG=SHADERS/(NAME+".frag")
SPV=SHADERS/(NAME+"_frag.spv")
ARRAY=SHADERS/"generated"/(NAME+"_frag.h")

def extract(src,name):
    m=re.search(r"(?m)^[a-zA-Z0-9_]+ "+re.escape(name)+r"\([^\n{}]*\)[^\n{}]*\{",src)
    if not m: raise ValueError("missing function "+name)
    start=m.start(); i=m.end(); depth=1
    while depth:
        if src[i]=="{": depth+=1
        if src[i]=="}": depth-=1
        i+=1
    return src[start:i]+"\n"

def replace_once(s,a,b):
    if s.count(a)!=1: raise ValueError("unexpected source anchor: "+a)
    return s.replace(a,b)

def specialize(src,gl,experimental=True):
    p="weather." if gl else ""
    v="vec3" if gl else "float3"
    # Uniform layout and resource declarations are unchanged.
    result=src[:src.index("float heightIntegral(")]
    for name in ("heightIntegral","cloudGradientNoise","cloudLightTransport","jointFogTau","jointSegment","planetaryRootsAt","planetaryRoots","planetaryAltitudeAt"):
        if name!="cloudGradientNoise" or not experimental:
            result+=extract(src,name)
            continue
        noise=extract(src,name)
        iv="ivec3" if gl else "int3"
        uv="uvec4" if gl else "uint4"
        load="texelFetch(cloudDensityAtlas,ivec2(tx,ty),0)" if gl else "cloudDensityAtlas.Load(int3(tx,ty,0))"
        outside="any(lessThan(local,ivec3(0)))||any(greaterThanEqual(local,ivec3(32)))" if gl else "any(local<0)||any(local>=32)"
        prefix=f"""    int octave=scale==1.0?0:scale==3.0?1:2;
    {iv} local=cell-{iv}({p}fogLayers[93+octave].xyz);
    bool hit={p}fogLayers[95].w==1.0&&!({outside});
    uint ids=0u;
    if(hit){{
        int tx=(local.z%8)*32+local.x,ty=octave*128+(local.z/8)*32+local.y;
        {uv} bytes={uv}({load}*255.0+0.5);
        ids=bytes.x|(bytes.y<<8)|(bytes.z<<16)|(bytes.w<<24);
    }}
"""
        noise=replace_once(noise,"    float sum=0.0;",prefix+"    float sum=0.0;")
        a=noise.index("        uint h=")
        b=noise.index("        float a=",a)
        segment=noise[a:b]
        dline=next(line for line in segment.splitlines() if " d=f-" in line)
        corner="x+2*y+4*z" if gl else "corner"
        hashcode=segment[:segment.index(dline)]
        noise=noise[:a]+f"        uint g;\n        if(hit)g=(ids>>(4*({corner})))&15u;\n        else{{\n"+hashcode+"            g=h&15u;\n        }\n"+dline+"\n"+noise[b:]
        result+=noise
    density=extract(src,"planetaryDensityAt")
    a=density.index("    float mask;")
    b=density.index("    float vertical=",a)
    density=density[:a]+"""    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
    float mask=coverage>=1.0?1.0:smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
"""+density[b:]
    if experimental:
        density=replace_once(density,"    float vertical=", "    if("+p+"cloudDetail.y==1.0&&mask==0.0)return 0.0;\n    float vertical=")
    density=density.replace("planetaryNoise(","cloudGradientNoise(")
    if not experimental:
        result+=density
    else:
        # Share exact radial length between altitude recovery and density.
        # Keep the original density function callable for the reference path.
        density=replace_once(density,"float planetaryDensityAt("+v+" pos,float sampleAlt) {",
            "float planetaryDensityRadial("+v+" pos,float sampleAlt,float radial) {")
        density=replace_once(density,"    float radial=length(pos);\n","")
        result+=density
        result+=f"float planetaryDensityAt({v} pos,float sampleAlt) {{return planetaryDensityRadial(pos,sampleAlt,length(pos));}}\n"
    solar=extract(src,"planetarySolarTau")
    solar=replace_once(solar,"int samples="+p+"cloudMax.y>0.5?4:12;","const int samples=12;")
    solar=re.sub(r"    PlanetaryLatticeCache [^\n]+\n","",solar)
    solar=replace_once(solar,"planetaryDensityCached(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t),c1,c3,c8)","planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t))")
    if experimental:
        # Factor the unchanged sun direction and ray origin dot product once
        # per solar interval, not once per density sample. Match the original
        # position, length, altitude expression and quadrature order.
        solar=replace_once(solar,"    float ds=(b-a)/float(samples),sum=0.0;",
        "    float ds=(b-a)/float(samples),sum=0.0;\n    bool reuse="+p+"fogLayers[92].w==1.0;\n    float twiceDot=2.0*dot(pos,sun);")
        solar=replace_once(solar,"        sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));",
        f"""        if(reuse){{
            {v} samplePos=pos+sun*t;
            float radial=length(samplePos);
            float sampleAlt=alt+t*(twiceDot+t)/max(1.0,radial+{p}cloudInvRadiiPeak.x+alt);
            sum+=planetaryDensityRadial(samplePos,sampleAlt,radial);
        }}else sum+=planetaryDensityAt(pos+sun*t,planetaryAltitudeAt(pos,alt,sun,t));
""".rstrip())
    result+=solar
    sunlight=extract(src,"planetarySolarT")
    a=sunlight.index("    // An outward ray")
    b=sunlight.index("    if(!outward",a)
    sunlight=sunlight[:a]+sunlight[b:]
    sunlight=sunlight.replace("!outward&&","")
    a=sunlight.index("    // Only outward")
    b=sunlight.index("    if(planetaryRootsAt",a)
    sunlight=sunlight[:a]+sunlight[b:]
    result+=sunlight
    interval=extract(src,"planetaryInterval")
    a=interval.index("    bool fast=")
    b=interval.index("    float ds=",a)
    interval=interval[:a]+"    const int samples=64;\n"+interval[b:]
    interval=re.sub(r"    (float cachedSolar|int lastSolar|PlanetaryLatticeCache)[^\n]*\n","",interval)
    interval=replace_once(interval,"        if(fast&&T<=residualLimit)return true;\n","        if("+p+"cloudDetail.y==1.0&&T==0.0)return true;\n" if experimental else "")
    interval=replace_once(interval,"planetaryDensityCached(pos,alt,c1,c3,c8)","planetaryDensityAt(pos,alt)")
    a=interval.index("            // Reuse sunlight")
    b=interval.index("            source=",a)
    interval=interval[:a]+"            float cachedSolar=1.0;\n            if("+p+"cloudDetail.y!=1.0||any("+p+"cloudSun.rgb!= "+v+"(0.0)))cachedSolar=planetarySolarT(pos,alt);\n"+interval[b:]
    if gl: interval=interval.replace("any(weather.cloudSun.rgb!= vec3(0.0))","any(notEqual(weather.cloudSun.rgb,vec3(0.0)))")
    else: interval=interval.replace("any(cloudSun.rgb!= float3(0.0))","any(cloudSun.rgb!= float3(0.0,0.0,0.0))")
    if not experimental:
        a=interval.index("            float cachedSolar=1.0;")
        b=interval.index("            source=",a)
        interval=interval[:a]+"            float cachedSolar=planetarySolarT(pos,alt);\n"+interval[b:]
    result+=interval
    result+=extract(src,"planetaryWeather")
    main=extract(src,"main" if gl else "PSMain")
    a=main.index("    ivec2 transportDims=" if gl else "    uint tw,th;")
    b=main.index("    vec2 uv=" if gl else "    float2 uv=",a)
    main=main[:a]+("    ivec2 rasterDims=dimensions;\n" if gl else "    uint2 rasterDims=uint2(w,h);\n")+main[b:]
    a=main.index("    if("+p+"cloudCenterActive.w==5.0)")
    main=main[:a]+("    vec4 transport=planetaryWeather(ray,path,sceneSample.rgb);\n    outColor=vec4(transport.rgb+transport.a*sceneSample.rgb,1);\n}\n" if gl else "    float4 transport=planetaryWeather(ray,path,sceneSample.rgb);\n    return float4(transport.rgb+transport.a*sceneSample.rgb,1);\n}\n")
    return result+main

def main():
    ap=argparse.ArgumentParser(); g=ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true")
    args=ap.parse_args()
    # Do not let a compact helper consume a subsequent function on the same line.
    one_line="float f(float x){return x;}"
    assert extract(one_line+"float g(float x){return x+1;}"+chr(10),"f")==one_line+chr(10)
    source=SOURCE.read_text(encoding="utf-8")
    outputs={}
    sizes=[]
    for experimental,name,symbol in ((True,NAME,"Reference"),(False,"black_horizon_planetary_clean","Clean")):
        variants=[]
        for lang in ("Hlsl","Glsl"):
            m=re.search(r'kWeatherPerPixel'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',source,re.S)
            if not m:raise ValueError("missing canonical "+lang)
            variants.append(specialize(m.group(1),lang=="Glsl",experimental))
        cpp="#pragma once\n// Generated by compile_planetary_reference_shader.py; do not edit.\nnamespace black::horizon::shaders {\n"
        for lang,src in zip(("Hlsl","Glsl"),variants):
            cpp+='inline constexpr char kPlanetary'+symbol+lang+'[] = R"BH('+src+')BH";\n'
        cpp+="}\n"
        with tempfile.TemporaryDirectory() as tmp:
            f=pathlib.Path(tmp)/"planet.frag"; s=pathlib.Path(tmp)/"planet.spv"
            f.write_text(variants[1],encoding="utf-8",newline="\n")
            subprocess.run([str(tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(s)],check=True)
            subprocess.run([str(tool("spirv-val")),"--target-env","vulkan1.0",str(s)],check=True)
            data=s.read_bytes()
        outputs.update({SHADERS/(name+"_sources.h"):cpp.encode(),SHADERS/(name+".frag"):variants[1].encode(),
            SHADERS/(name+"_frag.spv"):data,SHADERS/"generated"/(name+"_frag.h"):header(data).encode()})
        sizes.append(f"{symbol}={len(data)} bytes")
    if args.write:
        for path,content in outputs.items():path.write_bytes(content)
    elif any(not output_matches(path,content) for path,content in outputs.items()):
        print("Planetary shader variants STALE");return 1
    print("Planetary shaders synchronized:",", ".join(sizes))
    return 0
if __name__=="__main__":raise SystemExit(main())
