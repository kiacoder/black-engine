"""Compact sparse surface-cache fragment shader derived from GI005E."""
import argparse,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]/"engine/shaders"
p=argparse.ArgumentParser();p.add_argument("--check",action="store_true");args=p.parse_args()
src=(root/"black_horizon_gi_surface_sources.h").read_text()
out="#pragma once\nnamespace black::horizon::shaders {\n"
for lang in ("Hlsl","Glsl"):
    s=re.search(r'kGiSurfacePixel'+lang+r'\[\]\s*=\s*R"BH\((.*?)\)BH"',src,re.S).group(1)
    a=s.index("V3 fetch(");b=s.index("V3 sampleSurface(")
    s=s[:a]+"""V3 fetch(uint index){
    uint p=index*4u;
    return V3(F(cache[p]),F(cache[p+1u]),F(cache[p+2u]));
}
uint valid(uint index){return (cache[index*4u+3u]&256u)!=0u?1u:0u;}
"""+s[b:]
    for i in range(4):s=s.replace(f"cache[i{i}*24u+11u]",f"cache[i{i}*4u+3u]")
    anchor="    // Independent linear material term;"
    assert s.count(anchor)==1
    s=s.replace(anchor,"""    uint fineSide=side*2u;
    I2 fine=clamp(I2(floor(pixel*float(fineSide)/float(extent))),I2(0,0),I2(int(fineSide)-1,int(fineSide)-1));
    uint slot=cache[(side*side+cfg[3])*4u+uint(fine.y)*fineSide+uint(fine.x)];
    if(slot<cfg[3])energy=fetch(side*side+slot);
"""+anchor)
    out+=f'inline constexpr char kGiAdaptiveSurfacePixel{lang}[] = R"BH({s})BH";\n'
out+="}\n";path=root/"black_horizon_gi_adaptive_surface_sources.h"
if args.check:
    if not path.exists() or path.read_text()!=out:raise SystemExit("adaptive surface stale")
else:path.write_text(out,encoding="utf-8",newline="\n")
print("adaptive surface sources synchronized")
