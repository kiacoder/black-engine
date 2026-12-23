"""Independent native cache byte/geometry oracle for the original SDK instance fixture."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def need(ok, explanation):
    if not ok:
        raise RuntimeError(explanation)


class Cursor:
    def __init__(self, data):
        self.data, self.pos = data, 0

    def take(self, n):
        need(0 <= n <= len(self.data)-self.pos, "truncated cache")
        out = self.data[self.pos:self.pos+n]
        self.pos += n
        return out

    def read(self, fmt):
        return struct.unpack("<"+fmt, self.take(struct.calcsize("<"+fmt)))

    def count(self):
        return self.read("I")[0]

    def array(self, fmt):
        n = self.count()
        need(n <= 100, "unexpected instance fixture array size")
        return [self.read(fmt) for _ in range(n)]


def validate(path):
    raw = path.read_bytes()
    magic, version, length, crc = struct.unpack_from("<8sIQI", raw)
    need(magic == b"BLACKGEO" and version == 1 and length == len(raw)-24
         and zlib.crc32(raw[24:]) == crc, "bad cache header")
    outer = Cursor(raw[24:])
    need(outer.read("II") == (2, 2), "expected native Alembic two-frame cache")
    for frame in range(2):
        seconds, size = outer.read("dQ")
        need(seconds == frame+1, "wrong authored sample clock")
        c = Cursor(outer.take(size))
        expected = ["/prototype/mesh/surface"]
        if frame == 0:
            expected.append("/direct/copied/surface")
        expected += ["/bundle/link/mesh/surface", "/mirror/cluster/link/mesh/surface"]
        need(c.count() == len(expected), "wrong per-use visibility")
        for label in expected:
            name = c.take(c.count()).decode("utf-8")
            need(name == label, f"incorrect logical instance path {name}")
            verts = c.array("ffffff")
            indices = [v[0] for v in c.array("I")]
            normals, tangents, uv = c.array("fff"), c.array("ffff"), c.array("ff")
            for fmt in ("HHHH", "ffff", "HHHH", "ffff"):
                need(not c.array(fmt), "unexpected skin stream")
            c.array("I")
            c.read("ff")
            need(c.read("B") == (0,), "unexpected shader")
            mirror = label.startswith("/mirror/")
            direct = label.startswith("/direct/")
            x = 10 if direct else 20-2*(2+frame) if mirror else 2+frame
            want = [(x,0,frame), (x,1,frame), (x+(-2 if mirror else 1),0,frame)]
            need([v[:3] for v in verts] == want, f"wrong position {label}: {verts}")
            need(indices == ([0,1,2] if mirror else [0,2,1]), f"wrong winding {label}")
            need(normals == [(0.,0.,1.)]*3 and not tangents
                 and uv == [(0.,1.),(0.,0.),(1.,1.)], f"wrong attributes {label}")
        need(c.pos == len(c.data), "unexpected trailing frame bytes")
        print(f"PASS frame={frame} seconds={seconds:g} visible_parts={len(expected)} exact positions/normals/UV/winding/names")
    need(outer.pos == len(outer.data), "unexpected trailing cache bytes")
    return hashlib.sha256(raw).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--strict", action="store_true", help="require actual Linux isolated cook")
    parser.add_argument("--output", type=Path, help="copy validated cache exclusively for proof")
    args = parser.parse_args()
    tool = Path(__file__).resolve().parents[1] / "tools/alembic_import_isolated.py"
    cli = args.cli.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="black-abc-instance-test-") as tmp:
        root = Path(tmp)
        source = root / "instance.abc"
        source.write_bytes(args.source.read_bytes())
        out = root / "instance.bgcache"
        argv = ([sys.executable,str(tool),"--cli",str(cli),str(source),str(out)]
                if args.strict else [str(cli),"alembic-cook",str(source),str(out)])
        result = subprocess.run(argv, capture_output=True, text=True, timeout=90)
        need(result.returncode == 0, f"cook refused: {result.stderr}")
        print(result.stdout.strip())
        source.unlink()
        for mode in ("play","stream-play"):
            result = subprocess.run([str(cli),mode,str(out)],capture_output=True,text=True,timeout=30)
            need(result.returncode == 0, f"source-free {mode} failed: {result.stderr}")
            print(result.stdout.strip())
        sha = validate(out)
        if args.output:
            with args.output.open("xb") as f:
                f.write(out.read_bytes())
        print(f"ALEMBIC_INSTANCE_CACHE_ORACLE PASS sha256={sha} strict={args.strict}")


if __name__ == "__main__":
    main()