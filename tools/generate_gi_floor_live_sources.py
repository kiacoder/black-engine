"""Opt-in floor-chart native PBR variants, preserving the existing local shadow path."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
src=(root/"black_horizon_local_shadow_live_sources.h").read_text()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for family in ("Normal","Pbr"):
    for lang in ("Hlsl","Glsl"):
        h=lang=="Hlsl"
        s=re.search(r'kLocalShadow'+family+'Pixel'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
        v3="float3" if h else "vec3";v4="float4" if h else "vec4";v2="float2" if h else "vec2";i2="int2" if h else "ivec2"
        # Use existing, tested inverse view/projection reconstruction.
        fn=r"""
V3 floorEnergy(uint index){
    uint p=144u+index*4u;
    return V3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));
}
V3 floorBounce(float px,float py,float deviceDepth,V3 normal,V3 base,float metal){
    if(normal.y<.9)return V3(0,0,0);
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    V4 p=V4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    V3 world=V3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    if(abs(world.y-32.76)>.05||world.x<2.0||world.x>8.0||world.z< -2.0||world.z>4.0)return V3(0,0,0);
    V2 uv=(world.xz-V2(2,-2))/6.0;
    V2 texel=clamp(uv*128.0-.5,V2(0,0),V2(127,127));
    I2 a=I2(floor(texel)),b=min(a+I2(1,1),I2(127,127));
    V2 f=texel-V2(a);
    uint i0=uint(a.y)*128u+uint(a.x),i1=uint(a.y)*128u+uint(b.x),i2=uint(b.y)*128u+uint(a.x),i3=uint(b.y)*128u+uint(b.x);
    uint nearest=uint(f.y<.5?a.y:b.y)*128u+uint(f.x<.5?a.x:b.x);
    V3 energy=floorEnergy(nearest);
    uint m=pointTable[144u+i0*4u+3u];
    if(m!=0u&&m==pointTable[144u+i1*4u+3u]&&m==pointTable[144u+i2*4u+3u]&&m==pointTable[144u+i3*4u+3u])
        energy=MIX(MIX(floorEnergy(i0),floorEnergy(i1),f.x),MIX(floorEnergy(i2),floorEnergy(i3),f.x),f.y);
    // Fade only at the explicitly bounded chart border; no environment term.
    float edge=min(min(uv.x,1.0-uv.x),min(uv.y,1.0-uv.y));
    return energy*base*((1.0-metal)/3.14159265358979323846)*smoothstep(0.0,.025,edge);
}
"""
        for a,b in [("V3",v3),("V4",v4),("V2",v2),("I2",i2),("MIX","lerp" if h else "mix")]:fn=fn.replace(a,b)
        anchor="float4 PSMain(" if h else "void main()"
        assert s.count(anchor)==1
        s=s.replace(anchor,fn+anchor)
        anchor=v3+" diagnosticEnvironment="
        assert s.count(anchor)==1
        flags="roughnessEnvScale.w" if h else "params.roughnessEnvScale.w"
        xyz="input.position.x,input.position.y,input.position.z,input.normal" if h else "gl_FragCoord.x,gl_FragCoord.y,gl_FragCoord.z,fragNormal"
        s=s.replace(anchor,f"if((uint({flags})&32768u)!=0u)directRadiance+=floorBounce({xyz},base,metal);\n    "+anchor)
        out+=f'inline constexpr char kGiFloor{family}Pixel{lang}[] = R"BH({s})BH";\n'
out+="}\n";path=root/"black_horizon_gi_floor_live_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("GI floor stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("Four live floor GI variants synchronized")
