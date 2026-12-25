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
reference=(SHADERS/"black_horizon_planetary_reference_sources.h").read_text()
sources={}
for lang in ("Hlsl","Glsl"):
    src=re.search(r'kPlanetaryCached'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',clean,re.S).group(1)
    ref=re.search(r'kPlanetaryReference'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',reference,re.S).group(1)
    gl=lang=="Glsl";v="vec3" if gl else "float3"
    # Existing exact integer gradient atlas, with procedural fallback.
    a=src.index("float cloudGradientNoise(");b=src.index("float cloudLightTransport(",a)
    c=ref.index("float cloudGradientNoise(");d=ref.index("float cloudLightTransport(",c)
    src=src[:a]+ref[c:d]+src[b:]
    a=src.index("    "+v+" weatherPos=");b=src.index("    float vertical=",a)
    src=src[:a]+("""    float mask=1.0;
    if(coverage<1.0){
        V weatherPos=(pos*(R/radial)-offset)/scale;
        float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
        mask=smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
        if(mask<=0.0)return 0.0;
    }
    V detailPos=(pos-offset)/scale;
""".replace("V ",v+" "))+src[b:]
    sources[lang]=src
stem="black_cloud_planetary_shared"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryShared'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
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
