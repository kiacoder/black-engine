"""Independent cooked-v1 compatibility asset and STEP rig source fixture."""
import json, pathlib, struct, zlib
out=pathlib.Path(__file__).parent
source=out.parent/"interchange_skin8/eight_morph.gltf"
doc=json.loads(source.read_text())
doc["animations"][0]["samplers"][0]["interpolation"]="STEP"
(out/"step_rig.gltf").write_text(json.dumps(doc,separators=(",",":"))+"\n",encoding="utf-8")
b=bytearray()
def u(x):b.extend(struct.pack("<I",x))
def u8(x):b.extend(struct.pack("<B",x))
def f(*values):b.extend(struct.pack("<"+"f"*len(values),*values))
def d(x):b.extend(struct.pack("<d",x))
def string(s):
    v=s.encode("utf-8");u(len(v));b.extend(v)
I=(1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1)
u(1);u(5) # 1 Hz static OBJ
u(1);u(0);u(0xffffffff);string("V1Triangle")
for x in [1,0,0,0]:u8(x)
for _ in range(3):f(*I)
u(1);string("Static");d(0);d(1)
u(0) # skins
u(1);u(0);u(0);u(0);u(0xffffffff)
u(3);f(0,0,0,1,1,1);f(1,0,0,1,1,1);f(0,1,0,1,1,1)
u(3);u(0);u(1);u(2)
for _ in range(8):u(0) # normal tangent uv, two joint pairs, triangle material ids
f(0,.78);u8(0) # no material
u(0) # morph target table
u(1);u(0) # per-node morph weights
for _ in range(2):
    for _ in range(3):f(*I)
header=b"BLACKCHR"+struct.pack("<IQI",1,len(b),zlib.crc32(b)&0xffffffff)
(out/"legacy_static_v1.bchar").write_bytes(header+b)
