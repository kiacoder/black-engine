"""Generate compact four-target material raster; depth gradients scaled by 1024."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS

def main():
    p=argparse.ArgumentParser();m=p.add_mutually_exclusive_group(required=True)
    m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
    args=p.parse_args()
    for kind in ("geometric","mapped"):
        name="black_scene_gbuffer_"+kind+"_fused_compact_plane"
        src=(SHADERS/("black_scene_gbuffer_"+kind+".frag")).read_text()
        assert src.count("} params;")==1 and src.count("    normalRoughness=vec4(n,rough);")==1
        src=src.replace("} params;","    vec4 emission;\n} params;\nlayout(binding=8) uniform sampler2D emissiveTexture;\nlayout(location=2) out vec4 emissionLeaf;")
        src=src.replace("    normalRoughness=vec4(n,rough);","""    normalRoughness=vec4(n,rough);
    float leaf=(params.alpha.z>1.5||(params.alpha.z>.5&&fragUv.x>=.375))?params.alpha.w:0.0;
    emissionLeaf=vec4(texture(emissiveTexture,fragUv).rgb*params.emission.rgb,1.0+leaf);""")
        src=src.replace("void main(){","layout(location=3) out vec4 rasterPlane;\nvoid main(){\n    vec2 slope=vec2(dFdxFine(gl_FragCoord.z),dFdyFine(gl_FragCoord.z));")
        src=src.replace("    emissionLeaf=", "    rasterPlane=vec4(slope*1024.0,0,1);\n    emissionLeaf=")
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
if __name__=="__main__":main()
