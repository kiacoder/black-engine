"""Diagnostic actual traversal counters; replaces HDR output, never a quality capture."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");args=p.parse_args()
name="black_scene_pbr_gi_traversal_telemetry_resolve"
src=(SHADERS/"black_scene_pbr_gi_fallback_fine_resolve.frag").read_text()
def rep(old,new):
    global src
    assert src.count(old)==1,old
    src=src.replace(old,new)
rep("layout(location=0) out vec4 result;", """layout(location=0) out vec4 result;
uint traceFullNodes=0u,traceCachedNodes=0u,traceTriangles=0u;
uint traceCalls=0u,traceFullCalls=0u,traceExhausted=0u,traceBlocked=0u,traceCertified=0u,tracePath=0u;
""")
a=src.index("uint giSegment(");b=src.index("float giSupportVisibility(",a)
part=src[a:b]
assert part.count("++nt;")==2 and part.count("++tt;")==2
part=part.replace("++nt;","++nt;++traceFullNodes;",1)
i=part.index("uint giCachedSegment(")
part=part[:i]+part[i:].replace("++nt;","++nt;++traceCachedNodes;")
part=part.replace("++tt;","++tt;++traceTriangles;")
part=part.replace("if(count==0xffffffffu)return giSegment(o,d,distance,nt,tt);","if(count==0xffffffffu){++traceFullCalls;return giSegment(o,d,distance,nt,tt);}")
src=src[:a]+part+src[b:]
rep("    vec3 energy=vec3(0,0,0);\n    float coverage=0.0,unresolvedWeight=0.0;","    tracePath=4u;\n    vec3 energy=vec3(0,0,0);\n    float coverage=0.0,unresolvedWeight=0.0;")
rep("    if(scene.giPolicy.w>2.5&&giSurfaceEnergy(world,geometricNormal,normal,chartEnergy))\n        return chartEnergy*base*((1.0-metal)/3.14159265358979323846);","    if(scene.giPolicy.w>2.5&&giSurfaceEnergy(world,geometricNormal,normal,chartEnergy)){tracePath=3u;return chartEnergy*base*((1.0-metal)/3.14159265358979323846);}")
rep("        }else if(visibility==2u)continue;","        }else if(visibility==2u){++traceCertified;continue;}")
rep("                uint state=giCachedSegment(","                ++traceCalls;uint state=giCachedSegment(")
rep("                if(state==2u){unresolvedWeight+=w;continue;}\n                if(state==1u)continue;","                if(state==2u){++traceExhausted;unresolvedWeight+=w;continue;}\n                if(state==1u){++traceBlocked;continue;}")
rep("        }\n        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;","        }else if(visibility==1u)++traceCertified;\n        uint probe=(corner.z*dims.y+corner.y)*dims.x+corner.x;")
rep("            indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);\n        else if(dot(primitive","            {tracePath=1u;indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);}\n        else if(dot(primitive")
rep("            indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);\n        else indirect=giWorldBounce","            {tracePath=2u;indirect=oriented*a.rgb*((1.0-a.a)/3.14159265358979323846);}\n        else indirect=giWorldBounce")
rep("    result=vec4(shadePbr(a.rgb,a.a,normal,n.w,cameraRay(),distance,gn,leaf)+em.rgb+indirect,distance);","""    uint flags=traceCalls|(traceFullCalls<<4u)|(traceExhausted<<8u)|(traceBlocked<<12u)|(traceCertified<<16u)|(tracePath<<20u);
    result=vec4(float(traceFullNodes),float(traceCachedNodes),float(traceTriangles),float(flags));""")
with tempfile.TemporaryDirectory() as tmp:
    f=Path(tmp)/"source.frag";b=Path(tmp)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True);data=b.read_bytes()
for path,content in {SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
    SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
    SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}.items():
    if args.write:path.write_bytes(content)
    elif not output_matches(path,content):raise SystemExit("stale "+str(path))
print(name,len(data),"bytes validated")
