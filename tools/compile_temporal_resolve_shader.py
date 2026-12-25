"""Compile standalone temporal reconstruction candidate."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True);m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true");args=p.parse_args()
name="black_horizon_temporal_resolve"
with tempfile.TemporaryDirectory() as tmp:
    b=Path(tmp)/"resolve.spv"
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(SHADERS/(name+".frag")),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
source=(SHADERS/(name+".frag")).read_text()
for path,content in {SHADERS/(name+"_frag.spv"):data,SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),SHADERS/("generated/"+name+"_source.h"):('R"BH('+source+')BH"\n').encode()}.items():
    if args.write:path.write_bytes(content)
    elif not output_matches(path,content):raise SystemExit("stale temporal shader: "+str(path))
print("Temporal resolve SPIR-V validated",len(data),"bytes")
