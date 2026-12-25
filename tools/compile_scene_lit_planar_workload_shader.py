"""V53: actual reflected-camera GI traversal telemetry, isolated to mirror output."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
for variant in ("geometric","mapped"):
    name=f"black_scene_lit_planar_{variant}_workload"
    src=(SHADERS/f"black_scene_lit_planar_{variant}_equal.frag").read_text(encoding="utf-8")
    def once(a,b):
        nonlocal_src=None
        global src
        if src.count(a)!=1:raise RuntimeError(f"{variant}: expected one {a!r}, found {src.count(a)}")
        src=src.replace(a,b)
    once("layout(location=0) out vec4 result;","""layout(location=0) out vec4 result;
uint traceFullNodes=0u,traceCachedNodes=0u,traceTriangles=0u;
uint traceEmpty=0u,traceBounded=0u,traceFullCalls=0u,traceNarrow=0u,traceExhausted=0u,traceBlocked=0u,traceChart=0u;
""")
    a=src.index("uint giSegment(");b=src.index("float giSupportVisibility(",a)
    part=src[a:b]
    if part.count("++nt;")!=2 or part.count("++tt;")!=2:raise RuntimeError("unexpected traversal counters")
    part=part.replace("++nt;","++nt;++traceFullNodes;",1)
    i=part.index("uint giCachedSegment(")
    part=part[:i]+part[i:].replace("++nt;","++nt;++traceCachedNodes;",1)
    part=part.replace("++tt;","++tt;++traceTriangles;")
    part=part.replace("if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);",
                      "if(count==0xffffffffu){++traceFullCalls;return giSegment(o,d,distance,nt,tt);}")
    part=part.replace("if(narrowCount!=0xffffffffu){","if(narrowCount!=0xffffffffu){++traceNarrow;")
    part=part.replace("    for(uint i=0u;i<count;++i){","    if(count==0u){++traceEmpty;return 0u;}\n    ++traceBounded;\n    for(uint i=0u;i<count;++i){")
    part=part.replace("if(nt>=giField[6u])return 2u;","if(nt>=giField[6u])return 2u;")
    src=src[:a]+part+src[b:]
    once("if(scene.giPolicy.w>2.5&&giSurfaceEnergy(world,geometricNormal,normal,chartEnergy))\n        return chartEnergy*base*((1.0-metal)/3.14159265358979323846);",
         "if(scene.giPolicy.w>2.5&&giSurfaceEnergy(world,geometricNormal,normal,chartEnergy)){traceChart=1u;return chartEnergy*base*((1.0-metal)/3.14159265358979323846);}")
    once("uint state=giCachedSegment(","uint state=giCachedSegment(")
    once("if(state==2u){unresolvedWeight+=w;continue;}\n                if(state==1u)continue;",
         "if(state==2u){++traceExhausted;unresolvedWeight+=w;continue;}\n                if(state==1u){++traceBlocked;continue;}")
    once("result=vec4(shadePbr(a.rgb,metal,n,rough,cameraRay(),distance,gn,leaf)+indirect+texture(emissionTex,fragUv).rgb*params.emission.rgb,distance);",
         """uint flags=traceEmpty|(traceBounded<<4u)|(traceFullCalls<<8u)|(traceNarrow<<12u)|(traceExhausted<<16u)|(traceBlocked<<20u);
    result=vec4(float(traceFullNodes+(traceChart<<14u)+(1u<<15u)),float(traceCachedNodes),float(traceTriangles),float(flags));""")
    with tempfile.TemporaryDirectory() as tmp:
        f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
    outputs={SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
             SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
             SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}
    for path,content in outputs.items():
        if args.write:path.write_bytes(content)
        elif not output_matches(path,content):raise SystemExit("stale "+str(path))
    print(name,len(data),"bytes validated")
