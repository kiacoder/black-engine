"""Bounded multi-chart native PBR variants. Preserve all default shaders."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
src=(root/"black_horizon_local_shadow_live_sources.h").read_text()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for family in ("Textured","Normal","Emissive","Pbr"):
    for lang in ("Hlsl","Glsl"):
        h=lang=="Hlsl"
        s=re.search(r'kLocalShadow'+family+'Pixel'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
        v3="float3" if h else "vec3";v4="float4" if h else "vec4";v2="float2" if h else "vec2";i2="int2" if h else "ivec2"
        fn=r"""
V3 chartEnergy(uint offset,uint index){
    uint p=offset+index*4u;
    return V3(F(pointTable[p]),F(pointTable[p+1u]),F(pointTable[p+2u]));
}
V3 chartBounce(float px,float py,float deviceDepth,V3 normal,V3 base,float metal,uint group){
    float d=shadowProjection.w/(deviceDepth+shadowProjection.z);
    V4 p=V4((px*shadowViewport.x-1.0)*d*shadowProjection.x,
        (1.0-py*shadowViewport.y)*d*shadowProjection.y,-d,1.0);
    V3 world=V3(dot(p,worldX),dot(p,worldY),dot(p,worldZ));
    for(uint i=0u;i<pointTable[144u];++i){
        uint c=145u+i*12u;
        if(pointTable[c]!=group)continue;
        uint face=pointTable[c+1u],axis=face/2u;
        float signN=(face%2u)==0u?1.0:-1.0;
        if(normal[axis]*signN<.9||abs(world[axis]-F(pointTable[c+4u]))>F(pointTable[c+9u]))continue;
        uint u=axis==0u?1u:0u,v=axis==2u?1u:2u;
        V2 pos=V2(world[u],world[v]),lo=V2(F(pointTable[c+5u]),F(pointTable[c+6u])),hi=V2(F(pointTable[c+7u]),F(pointTable[c+8u]));
        // Two-centimetre sample inset is clamped at the physical room edge.
        if(pos.x<lo.x-.021||pos.y<lo.y-.021||pos.x>hi.x+.021||pos.y>hi.y+.021)continue;
        uint w=pointTable[c+2u],h=pointTable[c+3u],offset=144u+pointTable[c+10u];
        V2 uv=clamp((pos-lo)/(hi-lo)*V2(float(w),float(h))-.5,V2(0,0),V2(float(w-1u),float(h-1u)));
        I2 a=I2(floor(uv)),b=min(a+I2(1,1),I2(int(w)-1,int(h)-1));V2 f=uv-V2(a);
        uint i0=uint(a.y)*w+uint(a.x),i1=uint(a.y)*w+uint(b.x),i2=uint(b.y)*w+uint(a.x),i3=uint(b.y)*w+uint(b.x);
        uint nearest=uint(f.y<.5?a.y:b.y)*w+uint(f.x<.5?a.x:b.x);
        V3 energy=chartEnergy(offset,nearest);
        uint m=pointTable[offset+i0*4u+3u];
        if(m!=0u&&m==pointTable[offset+i1*4u+3u]&&m==pointTable[offset+i2*4u+3u]&&m==pointTable[offset+i3*4u+3u])
            energy=MIX(MIX(chartEnergy(offset,i0),chartEnergy(offset,i1),f.x),MIX(chartEnergy(offset,i2),chartEnergy(offset,i3),f.x),f.y);
        return energy*base*((1.0-metal)/3.14159265358979323846);
    }
    return V3(0,0,0);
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
        s=s.replace(anchor,f"uint giGroup=(uint({flags})>>15u)&7u;\n    if(giGroup!=0u)directRadiance+=chartBounce({xyz},base,metal,giGroup);\n    "+anchor)
        out+=f'inline constexpr char kGiRoom{family}Pixel{lang}[] = R"BH({s})BH";\n'
out+="}\n";path=root/"black_horizon_gi_room_live_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("GI room stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("Eight live room GI variants synchronized")
