"""V57 opt-in 4x4 Gauss quadrature with unchanged per-emitter shadow resolution."""
from shaders.spirv_artifacts import output_matches
import argparse,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS

BASES=("black_bvg_live_queue_resolve","black_scene_pbr_gi_warped_triangle_resolve",
       "black_scene_lit_planar_geometric_equal","black_scene_lit_planar_mapped_equal")

def transform(src):
    def once(old,new):
        nonlocal src
        if src.count(old)!=1:raise ValueError(old)
        src=src.replace(old,new)
    once("int tile=scene.areaPolicy.x>.5?130:260;","int tile=130;")
    once("*260+ivec2(int(sampleIndex&1u),int(sampleIndex>>1u))*tile;",
         "*520+ivec2(int(sampleIndex&3u),int(sampleIndex>>2u))*tile;")
    once("vec2 extent=scene.areaPolicy.yz*.57735026919;",
         "vec2 extent=scene.areaPolicy.yz*.8611363116;")
    once("for(uint k=0u;k<4u;++k){",
         """const vec4 nodes=vec4(-.8611363116,-.3399810436,.3399810436,.8611363116);
    const vec4 weights=vec4(.1739274226,.3260725774,.3260725774,.1739274226);
    for(uint k=0u;k<16u;++k){""")
    once("vec3 offset=vec3((k&1u)!=0u?1.0:-1.0,0,(k&2u)!=0u?1.0:-1.0)*vec3(scene.areaPolicy.y,0,scene.areaPolicy.z)*.57735026919;",
         "vec3 offset=vec3(nodes[k&3u]*scene.areaPolicy.y,0,nodes[k>>2u]*scene.areaPolicy.z);")
    once("ci.rgb*(.25*ci.w*falloff*falloff*l.y/max(d2,.01))",
         "ci.rgb*(weights[k&3u]*weights[k>>2u]*ci.w*falloff*falloff*l.y/max(d2,.01))")
    return src

def main():
    p=argparse.ArgumentParser(description=__doc__);g=p.add_mutually_exclusive_group(required=True)
    g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");a=p.parse_args()
    for base in BASES:
        name=base+"_area16";src=transform((SHADERS/(base+".frag")).read_text())
        with tempfile.TemporaryDirectory() as t:
            f=Path(t)/"shader.frag";b=Path(t)/"shader.spv";f.write_text(src,encoding="utf-8",newline="\n")
            subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(f),"-o",str(b)],check=True)
            subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
            data=b.read_bytes()
        outputs={SHADERS/(name+".frag"):src.encode(),SHADERS/(name+"_frag.spv"):data,
                 SHADERS/("generated/"+name+"_frag.h"):generated_header(data).encode(),
                 SHADERS/("generated/"+name+"_source.h"):('R"BH('+src+')BH"\n').encode()}
        for f,v in outputs.items():
            if a.write:f.write_bytes(v)
            elif not output_matches(f,v):raise ValueError("stale "+str(f))
        print(name,len(data),"bytes validated")
if __name__=="__main__":main()
