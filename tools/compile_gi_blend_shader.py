"""Compile and validate the native temporal GI shader."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
name="black_horizon_gi_blend"
src=re.search(r'kGiBlendGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/(name+"_sources.h")).read_text(),re.S).group(1)
with tempfile.TemporaryDirectory() as tmp:
    a=Path(tmp)/"blend.comp";b=Path(tmp)/"blend.spv"
    a.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=comp",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
for k,v in {SHADERS/(name+".comp"):src.encode(),SHADERS/(name+"_comp.spv"):data,SHADERS/("generated/"+name+"_comp.h"):generated_header(data).encode()}.items():
    if args.write:k.write_bytes(v)
    elif not output_matches(k,v):raise SystemExit("GI blend stale: "+str(k))
print(name,len(data),"bytes")
