"""Regenerate the native Horizon baked-sky HLSL/GLSL and Vulkan module."""
from pathlib import Path
import argparse,struct,subprocess,tempfile
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("glslc")
p.add_argument("--check",action="store_true")
a=p.parse_args()
root=Path(__file__).resolve().parents[2]/"engine/shaders"
src=root/"horizon_baked_sky.frag"
with tempfile.TemporaryDirectory() as d:
    f=Path(d)/"sky.spv"
    subprocess.run([a.glslc,"--target-env=vulkan1.1","-O",str(src),"-o",str(f)],check=True)
    words=[f"0x{v:08x}u" for v, in struct.iter_unpack("<I",f.read_bytes())]
body=["#pragma once","#include <cstdint>","namespace black::horizon::shaders {"]
for name,path in [("Glsl",src),("Hlsl",root/"horizon_baked_sky.hlsl")]:
    body += [f'inline constexpr char kBakedSky{name}[]=R"BH({path.read_text(encoding="ascii")})BH";']
body+=['inline constexpr std::uint32_t kBakedSkySpirv[]={']
body+=['    '+', '.join(words[i:i+8])+',' for i in range(0,len(words),8)]
body+=['};','}', '']
out=root/"generated/horizon_baked_sky.h"
data="\n".join(body)
if a.check:
    assert out.read_text(encoding="ascii")==data
else:
    out.write_bytes(data.encode("ascii"))
