"""Generate BEP011 normal/emissive PBR work-elimination variant."""
from shaders.spirv_artifacts import output_matches
from pathlib import Path
import argparse
import re
import subprocess
import tempfile
from compile_preview_shader import find_tool, generated_header, SHADERS

SOURCE=SHADERS/"black_horizon_emissive_pbr_sources.h"
OUT=SHADERS/"black_horizon_pbr_work_skip_sources.h"
FRAG=SHADERS/"black_horizon_pbr_work_skip.frag"
SPV=SHADERS/"black_horizon_pbr_work_skip_frag.spv"
ARRAY=SHADERS/"generated"/"black_horizon_pbr_work_skip_frag.h"

def variant(gl):
    suffix="Glsl" if gl else "Hlsl"
    raw=re.search(r'kNormalEmissivePbrPixel'+suffix+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',SOURCE.read_text(),re.S).group(1)
    start=raw.index("    vec3 n=normalize(fragNormal);" if gl else "    float3 n=normalize(input.normal);")
    alpha=raw.index("    vec4 albedoSample=" if gl else "    float4 albedoSample=",start)
    end=raw.index("    vec3 base=" if gl else "    float3 base=",alpha)
    if gl:
        skip="""    // No normal, MR or BRDF work when neither lighting term contributes.
    if ((sceneLighting.parameters.x<=0.5 || sceneLighting.colorAndLux.w<=0.0) && params.roughnessEnvScale.y<=0.0) {
        float outputAlpha=params.alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
        outColor=vec4(vec3(0.0)+vec3(0.0)+(params.emissiveFactor.xyz*textureLod(emissiveTexture,fragUv,0.0).rgb),outputAlpha);
        return;
    }
"""
    else:
        skip="""    [branch] if ((sceneLightingParameters.x<=0.5 || sceneColorAndLux.w<=0.0) && roughnessEnvScale.y<=0.0) {
        float outputAlpha=alphaPolicy.z>1.5 ? combinedAlpha : 1.0;
        return float4(float3(0,0,0)+float3(0,0,0)+(emissiveFactor.xyz*emissiveTexture.SampleLevel(emissiveSampler,input.uv,0).rgb),outputAlpha);
    }
"""
    return raw[:start]+raw[alpha:end]+skip+raw[start:alpha]+raw[end:]

def main():
    ap=argparse.ArgumentParser()
    m=ap.add_mutually_exclusive_group(required=True)
    m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
    args=ap.parse_args()
    h,g=variant(False),variant(True)
    header='#pragma once\n// Generated from the reference normal-emissive PBR shader.\nnamespace black::horizon::shaders {\n'
    header+='inline constexpr char kPbrWorkSkipPixelHlsl[] = R"BH('+h+')BH";\n'
    header+='inline constexpr char kPbrWorkSkipPixelGlsl[] = R"BH('+g+')BH";\n}\n'
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/"shader.frag";dst=Path(tmp)/"shader.spv"
        src.write_text(g,encoding="utf-8",newline="\n")
        subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(src),"-o",str(dst)],check=True)
        subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(dst)],check=True)
        data=dst.read_bytes()
    outputs={OUT:header.encode(),FRAG:g.encode(),SPV:data,ARRAY:generated_header(data).encode()}
    if args.write:
        for p,d in outputs.items():p.write_bytes(d)
    elif any(not output_matches(p,d) for p,d in outputs.items()):
        raise SystemExit("PBR work-skip shader stale")
    print("BEP011 PBR work-skip shader synchronized",len(data),"SPIR-V bytes")
if __name__=="__main__":main()
