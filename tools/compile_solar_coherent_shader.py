"""Generate and verify BC017 live cache receiver from the clean reference."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
parser=argparse.ArgumentParser()
m=parser.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=parser.parse_args()
clean=(SHADERS/"black_cloud_planetary_cached_sources.h").read_text()
sources={}
for lang in ("Hlsl","Glsl"):
    src=re.search(r'kPlanetaryCached'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',clean,re.S).group(1)
    gl=lang=="Glsl";v="vec3" if gl else "float3";iv="ivec3" if gl else "int3";prefix="weather." if gl else ""
    loop="" if gl else "[loop] "
    # Preserve original weighted corner summation order. Cache the eight
    # four-bit gradient indices, not the interpolated noise value.
    helper="""struct NoiseCell { IV cell; uint packed; bool valid; };
float coherentNoise(V q,float scale,inout NoiseCell cache){
    V p=q*scale+17.0;
    IV cell=IV(floor(p));
    if(!cache.valid||!ALL){
        uint codes=0u;
        LOOPfor(int corner=0;corner<8;++corner){
            int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
            uint h=uint(cell.x+x)*73856093u ^ uint(cell.y+y)*19349663u ^ uint(cell.z+z)*83492791u;
            h^=h>>16;h*=0x7feb352du;h^=h>>15;
            codes|=(h&15u)<<uint(corner*4);
        }
        cache.cell=cell;cache.packed=codes;cache.valid=true;
    }
    V f=p-V(cell);
    V u=f*f*f*(f*(f*6.0-15.0)+10.0);
    float sum=0.0;
    LOOPfor(int corner=0;corner<8;++corner){
        int x=corner&1,y=(corner>>1)&1,z=(corner>>2)&1;
        V d=f-V(x,y,z);
        uint g=(cache.packed>>uint(corner*4))&15u;
        float a=g<8u?d.x:d.y,b=g<4u?d.y:((g==12u||g==14u)?d.x:d.z);
        float val=((g&1u)!=0u?-a:a)+((g&2u)!=0u?-b:b);
        sum+=val*(x!=0?u.x:1.0-u.x)*(y!=0?u.y:1.0-u.y)*(z!=0?u.z:1.0-u.z);
    }
    return clamp(0.5+0.5*sum,0.0,1.0);
}
""".replace("IV",iv).replace("V ",v+" ").replace("V(",v+"(").replace("ALL","all(equal(cell,cache.cell))" if gl else "all(cell==cache.cell)").replace("LOOP",loop)
    i=src.index("float planetaryDensityAt(");j=src.index("float planetarySolarTau(",i)
    density=src[i:j]
    # Exact early skip for zero mask, and no weather octaves at full coverage.
    a=density.index("    "+v+" weatherPos=");b=density.index("    float vertical=",a)
    density=density[:a]+("""    float mask=1.0;
    if(coverage<1.0){
        V weatherPos=(pos*(R/radial)-offset)/scale;
        float pattern=0.7*cloudGradientNoise(weatherPos,1.0)+0.3*cloudGradientNoise(weatherPos,3.0);
        mask=smoothstep(0.0,1.0,(pattern-(1.0-coverage))/max(0.05,coverage*0.3));
        if(mask<=0.0)return 0.0;
    }
    V detailPos=(pos-offset)/scale;
""".replace("V ",v+" "))+density[b:]
    view=density.replace("planetaryDensityAt("+v+" pos,float sampleAlt)","coherentDensity("+v+" pos,float sampleAlt,float radial,inout NoiseCell c0,inout NoiseCell c1,inout NoiseCell c2)")
    view=view.replace("    float radial=length(pos);\n","")
    for name,freq,cache in (("weatherPos","1.0","c0"),("weatherPos","3.0","c1"),("detailPos","8.0","c2")):
        view=view.replace("cloudGradientNoise("+name+","+freq+")","coherentNoise("+name+","+freq+","+cache+")")
    src=src[:i]+helper+density+view+src[j:]
    # Keep original midpoint and altitude expression; share the identical
    # length(pos) between density and altitude, hoist the view dot product.
    a="    "+loop+"for(int i=0;i<samples;++i){"
    assert src.count(a)==1
    src=src.replace(a,"""    NoiseCell c0,c1,c2;
    c0.cell=c1.cell=c2.cell=IV(0,0,0);
    c0.packed=c1.packed=c2.packed=0u;
    c0.valid=c1.valid=c2.valid=false;
    float viewDot=dot(PcloudCenterActive.xyz,ray);
""".replace("IV",iv).replace("Pcloud",prefix+"cloud")+a)
    a="        float alt=planetaryAltitudeAt("+prefix+"cloudCenterActive.xyz,"+prefix+"cloudMax.x,ray,t);\n        float tc=planetaryDensityAt(pos,alt)"
    assert src.count(a)==1
    src=src.replace(a,("""        float radial=length(pos);
        float alt=PcloudMax.x+t*(2.0*viewDot+t)/max(1.0,radial+PcloudInvRadiiPeak.x+PcloudMax.x);
        float tc=coherentDensity(pos,alt,radial,c0,c1,c2)""".replace("Pcloud",prefix+"cloud")))
    sources[lang]=src
stem="black_cloud_planetary_coherent"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryCoherent'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
with tempfile.TemporaryDirectory() as temp:
    a=Path(temp)/"cached.frag";b=Path(temp)/"cached.spv"
    a.write_text(sources["Glsl"],encoding="utf-8",newline="\n")
    subprocess.run([str(find_tool("glslc")),"--target-env=vulkan1.0","-fshader-stage=frag",str(a),"-o",str(b)],check=True)
    subprocess.run([str(find_tool("spirv-val")),"--target-env","vulkan1.0",str(b)],check=True)
    data=b.read_bytes()
outputs={SHADERS/(stem+"_sources.h"):header.encode(),SHADERS/(stem+".frag"):sources["Glsl"].encode(),SHADERS/(stem+"_frag.spv"):data,SHADERS/("generated/"+stem+"_frag.h"):generated_header(data).encode()}
for path,data in outputs.items():
    if args.write:path.write_bytes(data)
    elif not output_matches(path,data):raise SystemExit("Stale shader "+str(path))
print(stem,"synchronized")
