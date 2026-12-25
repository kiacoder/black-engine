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
    gl=lang=="Glsl";prefix="weather." if gl else ""
    v="vec3" if gl else "float3"
    # Bound omitted *composited* radiance (including background) by T*M.
    # Use absolute radiance and safety slack for finite-precision accumulation.
    a=src.index("    "+v+" upper=");b=src.index("    if("+prefix+"cloudMax.x<0.0)",a)
    src=src[:a]+("""    V upper=abs(PcloudSource.rgb);
    if(PcloudSource.w>0.5)upper=abs(PcloudSunDirectionAlbedo.w)*(upper+abs(PcloudSun.rgb)*max(abs(phase),1.0));
    upper=max(max(upper,abs(hdr)),abs(PfogSource.rgb));
    float residualLimit=0.000005/max(1.0,max(upper.x,max(upper.y,upper.z)));
""".replace("V ",v+" ").replace("Pcloud",prefix+"cloud").replace("Pfog",prefix+"fog"))+src[b:]
    anchor="        jointSegment(jointFogTau(ray,left,right),tc,source,T,scatter);"
    assert src.count(anchor)==1
    src=src.replace(anchor,anchor+"\n        if(T<=residualLimit)return true;")
    sources[lang]=src
stem="black_cloud_planetary_terminate"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryTerminate'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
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
