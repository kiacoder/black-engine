"""Compile and validate GI004 native stackless BVH traversal."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
src=re.search(r'kGiTraceComputeGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',(SHADERS/"black_horizon_gi_trace_sources.h").read_text(),re.S).group(1)
with tempfile.TemporaryDirectory() as tmp:
    a=Path(tmp)/"trace.comp";b=Path(tmp)/"trace.spv"
    a.write_text(src,encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=comp",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
outputs={SHADERS/"black_horizon_gi_trace.comp":src.encode(),SHADERS/"black_horizon_gi_trace_comp.spv":data,SHADERS/"generated/black_horizon_gi_trace_comp.h":generated_header(data).encode()}
for k,v in outputs.items():
    if args.write:k.write_bytes(v)
    elif not output_matches(k,v):raise SystemExit("GI trace stale: "+str(k))
print("GI trace SPIR-V synchronized",len(data),"bytes")
