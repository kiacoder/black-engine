from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
for kind in ("Bake","Sample"):
    name="black_horizon_gi_visibility_"+kind.lower()
    src=re.search(r'kGiVisibility'+kind+r'ComputeGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/"black_horizon_gi_visibility_sources.h").read_text(),re.S).group(1)
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/"visibility.comp";b=Path(tmp)/"visibility.spv"
        a.write_text(src,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=comp",str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs={SHADERS/(name+".comp"):src.encode(),SHADERS/(name+"_comp.spv"):data,SHADERS/("generated/"+name+"_comp.h"):generated_header(data).encode()}
    for k,v in outputs.items():
        if args.write:k.write_bytes(v)
        elif not output_matches(k,v):raise SystemExit("GI visibility stale: "+str(k))
    print(name,len(data),"bytes")
