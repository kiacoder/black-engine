"""Compile and validate the native clustered-light compute reference."""
from shaders.spirv_artifacts import output_matches
import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from compile_preview_shader import find_tool, generated_header, SHADERS
p=argparse.ArgumentParser()
m=p.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=p.parse_args()
for symbol,stem in (("kClusteredLightingComputeGlsl","black_horizon_clustered_lighting"),
                    ("kClusterAxisAssignGlsl","black_horizon_cluster_axis_assign"),
                    ("kClusterAxisEvaluateGlsl","black_horizon_cluster_axis_evaluate"),
                    ("kClusterAxisRasterPixelGlsl","black_horizon_cluster_axis_raster"),
                    ("kLocalLightPbrPixelGlsl","black_horizon_local_light_pbr"),
                    ("kLocalLightTransformGlsl","black_horizon_local_light_transform"),
                    ("kLocalLightTexturedPixelGlsl","black_horizon_local_light_textured"),
                    ("kLocalLightNormalPixelGlsl","black_horizon_local_light_normal"),
                    ("kLocalLightEmissivePixelGlsl","black_horizon_local_light_emissive")):
    stage="frag" if "Pixel" in symbol else "comp"
    src=re.search(symbol+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',
        (SHADERS/"black_horizon_clustered_lighting_sources.h").read_text(),re.S).group(1)
    with tempfile.TemporaryDirectory() as tmp:
        a=Path(tmp)/("lighting."+stage);b=Path(tmp)/"lighting.spv"
        a.write_text(src,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage="+stage,str(a),"-o",str(b)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
        data=b.read_bytes()
    outputs={SHADERS/(stem+"."+stage):src.encode(),
        SHADERS/(stem+"_"+stage+".spv"):data,
        SHADERS/("generated/"+stem+"_"+stage+".h"):generated_header(data).encode()}
    if args.write:
        for k,v in outputs.items():k.write_bytes(v)
    elif any(not output_matches(k,v) for k,v in outputs.items()):
        raise SystemExit("Clustered light shader stale: "+stem)
    print(stem,"SPIR-V synchronized",len(data),"bytes")
