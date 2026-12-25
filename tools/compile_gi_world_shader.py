from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
for family in ("Textured","Normal","Emissive","Pbr"):
    for variant in ("","Penumbra","NoReflection","PenumbraNoReflection","Candidates","CandidatesReflection"):
        name="black_horizon_gi_world_"+family.lower()+{"":"","Penumbra":"_penumbra","NoReflection":"_no_reflection","PenumbraNoReflection":"_penumbra_no_reflection","Candidates":"_candidates","CandidatesReflection":"_candidates_reflection"}[variant]
        src=re.search(r'kGiWorld'+family+variant+r'PixelGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/"black_horizon_gi_world_sources.h").read_text(),re.S).group(1)
        with tempfile.TemporaryDirectory() as tmp:
            a=Path(tmp)/"room.frag";b=Path(tmp)/"room.spv"
            a.write_text(src,encoding="utf-8",newline="\n")
            subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
            subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
            data=b.read_bytes()
        outputs={SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode()}
        for k,v in outputs.items():
            if args.write:k.write_bytes(v)
            elif not output_matches(k,v):raise SystemExit("world GI stale: "+str(k))
        print(name,len(data),"bytes")
