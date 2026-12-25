"""Generate and verify BC017 live cache receiver from the clean reference."""
from shaders.spirv_artifacts import output_matches
import argparse,re,subprocess,tempfile
from pathlib import Path
from compile_preview_shader import find_tool,generated_header,SHADERS
parser=argparse.ArgumentParser()
m=parser.add_mutually_exclusive_group(required=True)
m.add_argument("--write",action="store_true");m.add_argument("--check",action="store_true")
args=parser.parse_args()
clean=(SHADERS/"black_horizon_planetary_clean_sources.h").read_text()
helper=r"""bool solarColumn(uint col,float lz,out float tau){
    uint i=4u+4u*col,first=solarTable[i],segments=solarTable[i+1u];
    tau=0.0;
    if(segments==0u||segments>256u||first>=solarTable[2]||segments>=solarTable[2]-first)return false;
    float q=clamp((lz-F(solarTable[i+2u]))*F(solarTable[i+3u]),0.0,1.0)*float(segments);
    uint z=min(uint(q),segments-1u);
    tau=MIX(F(solarOptical[first+z]),F(solarOptical[first+z+1u]),q-float(z));
    return true;
}
bool solarCache(VEC pos,float alt,VEC sun,out float result){
    result=0.0;
    if(alt<=PcloudInvRadiiPeak.y||alt>=PcloudInvRadiiPeak.z||dot(pos,sun)<0.15*length(pos))return false;
    uint w=solarTable[0],h=solarTable[1],i=4u+4u*w*h;
    VEC center=VEC(F(solarTable[i]),F(solarTable[i+1u]),F(solarTable[i+2u]));
    VEC right=VEC(F(solarTable[i+4u]),F(solarTable[i+5u]),F(solarTable[i+6u]));
    VEC up=VEC(F(solarTable[i+8u]),F(solarTable[i+9u]),F(solarTable[i+10u]));
    VEC delta=pos-center;
    float hw=F(solarTable[i+3u]),hh=F(solarTable[i+7u]),forward=F(solarTable[i+11u]),lz=dot(delta,sun);
    float lx=dot(delta,right),ly=dot(delta,up);
    if(abs(lx)>hw||abs(ly)>hh||lz<-8000.0||lz>forward)return false;
    if(planetaryAltitudeAt(pos,alt,sun,forward-lz)<=PcloudInvRadiiPeak.z+1.0)return false;
    float fx=clamp((lx+hw)/(2.0*hw),0.0,1.0)*float(w-1u);
    float fy=clamp((ly+hh)/(2.0*hh),0.0,1.0)*float(h-1u);
    uint x=min(uint(fx),w-2u),y=min(uint(fy),h-2u);
    float ux=fx-float(x),uy=fy-float(y),tau=0.0;
    for(uint dy=0u;dy<2u;++dy)for(uint dx=0u;dx<2u;++dx){
        float v;
        if(!solarColumn((y+dy)*w+x+dx,lz,v))return false;
        tau+=v*(dx!=0u?ux:1.0-ux)*(dy!=0u?uy:1.0-uy);
    }
    result=exp(-min(tau,100.0));return true;
}
"""
sources={}
for lang in ("Hlsl","Glsl"):
    src=re.search(r'kPlanetaryClean'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',clean,re.S).group(1)
    gl=lang=="Glsl";v="vec3" if gl else "float3";prefix="weather." if gl else ""
    declarations=("#define F uintBitsToFloat\nlayout(std430,set=0,binding=10) readonly buffer SolarOptical {uint solarOptical[];};\nlayout(std430,set=0,binding=11) readonly buffer SolarTable {uint solarTable[];};\n" if gl else "#define F asfloat\nStructuredBuffer<uint> solarOptical : register(t10);\nStructuredBuffer<uint> solarTable : register(t11);\n")
    i=src.index("float heightIntegral(");src=src[:i]+declarations+src[i:]
    h=helper.replace("VEC",v).replace("MIX","mix" if gl else "lerp").replace("Pcloud",prefix+"cloud")
    i=src.index("float planetarySolarT(");src=src[:i]+h+src[i:]
    anchor="    "+v+" sun="+prefix+"cloudSunDirectionAlbedo.xyz;"
    assert src.count(anchor)==1
    src=src.replace(anchor,anchor+"\n    float cached; if(solarCache(pos,alt,sun,cached))return cached;")
    sources[lang]=src
stem="black_cloud_planetary_cached"
header="#pragma once\nnamespace black::horizon::shaders {\n"+"".join('inline constexpr char kPlanetaryCached'+k+'[]=R"BH('+v+')BH";\n' for k,v in sources.items())+"}\n"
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
