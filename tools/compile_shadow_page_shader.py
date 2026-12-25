"""Compile and validate the native directional shadow page reference."""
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
for symbol,stem in (("kShadowPageVertexGlsl","black_horizon_shadow_page_vertex"),
                    ("kShadowPagePixelGlsl","black_horizon_shadow_page_pixel"),
                    ("kShadowMaskVertexGlsl","black_horizon_shadow_mask_vertex"),
                    ("kShadowMaskPixelGlsl","black_horizon_shadow_mask_pixel"),
                    ("kShadowReceiverPixelGlsl","black_horizon_shadow_receiver_pixel"),
                    ("kShadowAtlasReceiverPixelGlsl","black_horizon_shadow_atlas_receiver_pixel"),
                    ("kPointShadowReceiverPixelGlsl","black_horizon_point_shadow_receiver_pixel"),
                    ("kShadowClipmapVertexGlsl","black_horizon_shadow_clipmap_vertex"),
                    ("kShadowClipmapPixelGlsl","black_horizon_shadow_clipmap_pixel"),
                    ("kSunShadowTexturedPixelGlsl","black_horizon_sun_shadow_textured"),
                    ("kSunShadowNormalPixelGlsl","black_horizon_sun_shadow_normal"),
                    ("kSunShadowEmissivePixelGlsl","black_horizon_sun_shadow_emissive"),
                    ("kSunShadowPbrPixelGlsl","black_horizon_sun_shadow_pbr"),
                    ("kSunClipmapTexturedPixelGlsl","black_horizon_sun_clipmap_textured"),
                    ("kSunClipmapNormalPixelGlsl","black_horizon_sun_clipmap_normal"),
                    ("kSunClipmapEmissivePixelGlsl","black_horizon_sun_clipmap_emissive"),
                    ("kSunClipmapPbrPixelGlsl","black_horizon_sun_clipmap_pbr"),
                    ("kLocalShadowTexturedPixelGlsl","black_horizon_local_shadow_textured"),
                    ("kLocalShadowNormalPixelGlsl","black_horizon_local_shadow_normal"),
                    ("kLocalShadowEmissivePixelGlsl","black_horizon_local_shadow_emissive"),
                    ("kLocalShadowPbrPixelGlsl","black_horizon_local_shadow_pbr")) :
    stage="frag" if "Pixel" in symbol else "vert"
    src=re.search(symbol+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',
        (SHADERS/("black_horizon_local_shadow_live_sources.h" if symbol.startswith("kLocalShadow") else "black_horizon_shadow_sources.h")).read_text(),re.S).group(1)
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
        raise SystemExit("Shadow page shader stale: "+stem)
    print(stem,"SPIR-V synchronized",len(data),"bytes")
