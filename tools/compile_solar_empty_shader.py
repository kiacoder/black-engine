"""Generate and verify BC017 live cache receiver from the clean reference."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
parser=argparse.ArgumentParser()
m=parser.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=parser.parse_args()
clean=(SHADERS/"black_cloud_planetary_cached_sources.h").read_text()
sources={}
for lang in ("Hlsl","Glsl"):
    src=re.search(r'kPlanetaryCached'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',clean,re.S).group(1)
    gl=lang=="Glsl";v="vec3" if gl else "float3";iv="ivec3" if gl else "int3"
    helper="""bool certifiedEmpty(V q,float coverage){
    // Match the original noise coordinate domain; refuse distant coordinates
    // and an explicit boundary guard around every sixth-cell edge.
    if(coverage>0.5||ANY(abs(q)>V(1024.0)))return false;
    uint base=4u+4u*solarTable[0]*solarTable[1]+12u;
    if(solarTable[base]==0u)return false;
    V p=q+17.0;
    IV cell=IV(floor(p));
    IV origin=IV(F(solarTable[base+1u]),F(solarTable[base+2u]),F(solarTable[base+3u]));
    IV local=cell-origin;
    if(LOW||HIGH)return false;
    V f=(p-V(cell))*6.0;
    V edge=f-floor(f);
    if(EDGELOW||EDGEHIGH)return false;
    IV leaf=IV(floor(f));
    if(LEAFLOW||LEAFHIGH)return false;
    uint index=uint(local.x+4*(local.y+4*local.z))*216u+uint(leaf.x+6*(leaf.y+6*leaf.z));
    uint packed=solarTable[base+4u+index/2u];
    uint upper=(packed>>((index&1u)*16u))&65535u;
    // Integer bounds are rounded upward. Leave additional FP32 slack
    // for the separately rounded coarse/fine noise coordinates.
    return float(upper)*(1.0/65535.0)+0.005 < 1.0-coverage;
}
"""
    if gl:
        helper=helper.replace("ANY(abs(q)>V(1024.0))","any(greaterThan(abs(q),V(1024.0)))")
        for key,expr in (("LOW","any(lessThan(local,IV(0)))"),("HIGH","any(greaterThanEqual(local,IV(4)))"),("EDGELOW","any(lessThan(edge,V(0.002)))"),("EDGEHIGH","any(greaterThan(edge,V(0.998)))"),("LEAFLOW","any(lessThan(leaf,IV(0)))"),("LEAFHIGH","any(greaterThanEqual(leaf,IV(6)))")):
            # longer tokens first below
            pass
        pairs=(("LEAFLOW","any(lessThan(leaf,IV(0)))"),("LEAFHIGH","any(greaterThanEqual(leaf,IV(6)))"),("EDGELOW","any(lessThan(edge,V(0.002)))"),("EDGEHIGH","any(greaterThan(edge,V(0.998)))"),("LOW","any(lessThan(local,IV(0)))"),("HIGH","any(greaterThanEqual(local,IV(4)))"))
    else:
        helper=helper.replace("ANY","any").replace("V(1024.0)","V(1024.0,1024.0,1024.0)")
        pairs=(("LEAFLOW","any(leaf<0)"),("LEAFHIGH","any(leaf>=6)"),("EDGELOW","any(edge<0.002)"),("EDGEHIGH","any(edge>0.998)"),("LOW","any(local<0)"),("HIGH","any(local>=4)"))
    for key,value in pairs:helper=helper.replace(key,value)
    helper=helper.replace("IV",iv).replace("V ",v+" ").replace("V(",v+"(")
    i=src.index("float planetaryDensityAt(")
    src=src[:i]+helper+src[i:]
    anchor="    float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);"
    assert src.count(anchor)==1
    src=src.replace(anchor,"    if(certifiedEmpty(weatherPos,coverage))return 0.0;\n"+anchor)
    sources[lang]=src
stem="black_cloud_planetary_empty"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryEmpty'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
with tempfile.TemporaryDirectory() as temp:
    a=Path(temp)/"cached.frag";b=Path(temp)/"cached.spv"
    a.write_text(sources["Glsl"],encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
outputs={SHADERS/(stem+"_sources.h"):header.encode(),SHADERS/(stem+".frag"):sources["Glsl"].encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/("generated/"+stem+"_frag.h"):generated_header(data).encode()}
for path,data in outputs.items():
    if args.write:path.write_bytes(data)
    elif not output_matches(path,data):raise SystemExit("Stale shader "+str(path))
print(stem,"synchronized")
