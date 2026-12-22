"""Process-level fail-closed regression suite for the BLACKGEO eager and file-backed cache reader.

Only generated small cooked caches are mutated; this is not a vendor-parser
fuzzer or security certification. A native crash or timeout is a test failure.
"""
import argparse
import hashlib
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
HEADER = 24
RECORD_START = 32


def run(exe, args, expected):
    result = subprocess.run([str(exe), *map(str, args)], capture_output=True,
                            timeout=10)
    if result.returncode != expected:
        tail = (result.stdout + result.stderr)[-800:]
        raise AssertionError(f"{args[0]} returned {result.returncode}, expected {expected}: {tail!r}")
    return result.stdout


def edit(data, offset, fmt, value, *, repair_crc=False):
    changed = bytearray(data)
    struct.pack_into(fmt, changed, offset, value)
    if repair_crc:
        struct.pack_into("<I", changed, 20, zlib.crc32(changed[HEADER:]))
    return bytes(changed)


def mutations(data):
    for boundary in (0, 7, 8, 12, 20, 23, 24, 31, 32, 47, len(data)-1):
        yield f"truncate-{boundary}", data[:boundary]
    yield "trailing", data + b"\0"
    yield "version", edit(data, 8, "<I", 2)
    yield "payload-length", edit(data, 12, "<Q", 2**64-1)
    yield "bad-origin", edit(data, 24, "<I", 0xffffffff, repair_crc=True)
    for count in (0, 4097, 0xffffffff):
        yield f"count-{count}", edit(data, 28, "<I", count, repair_crc=True)
    for value, name in ((float("nan"), "nan"), (float("inf"), "inf"),
                        (1e10, "extreme")):
        yield f"time-{name}", edit(data, RECORD_START, "<d", value, repair_crc=True)
    for length in (0, 2**64-1):
        yield f"frame-length-{length}", edit(data, RECORD_START+8, "<Q", length, repair_crc=True)
    first_length, = struct.unpack_from("<Q", data, RECORD_START+8)
    second = RECORD_START+16+first_length
    first_time, = struct.unpack_from("<d", data, RECORD_START)
    yield "duplicate-time", edit(data, second, "<d", first_time, repair_crc=True)
    yield "decreasing-time", edit(data, second, "<d", first_time-1, repair_crc=True)
    yield "duration", edit(data, second, "<d", first_time+3601, repair_crc=True)
    # Distinct fixed offsets, spanning the complete encoded cache payload.
    # Bit flips without CRC repair must always be refused.
    rng = random.Random(0xB1AC6E0)
    for offset in sorted(rng.sample(range(HEADER, len(data)), min(64, len(data)-HEADER))):
        bad = bytearray(data)
        bad[offset] ^= 1 << rng.randrange(8)
        yield f"bitflip-{offset}", bytes(bad)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache-exe", type=Path, required=True)
    args = parser.parse_args()
    exe = args.cache_exe.resolve(strict=True)
    reference = ROOT / "tests/assets/interchange_corpus/khronos/Box/Box.glb"
    reference_hash = hashlib.sha256(reference.read_bytes()).digest()
    with tempfile.TemporaryDirectory(prefix="black-cache-boundaries-") as tmp:
        work = Path(tmp)
        for sample in ("a.glb", "b.glb"):
            (work / sample).write_bytes(reference.read_bytes())
        manifest = work / "sequence.tsv"
        manifest.write_text("BLACK_GEOMETRY_CACHE_V1\nexplicit\n-0.25\ta.glb\n1.25\tb.glb\n", encoding="ascii")
        valid = work / "valid.bgcache"
        run(exe, ["pack", manifest, valid], 0)
        data = valid.read_bytes()
        original_result = run(exe, ["play", valid], 0)
        assert b"SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in original_result
        count = 0
        for name, candidate in mutations(data):
            bad = work / (name + ".bgcache")
            bad.write_bytes(candidate)
            run(exe, ["inspect", bad], 1)
            run(exe, ["stream-inspect", bad], 1)
            assert bad.read_bytes() == candidate, name
            count += 1
        # Create a minimal legitimate mixed-visibility v2 archive by preserving
        # a genuine native v1 encoded part payload verbatim. This is separate
        # from SDK-generated visibility input and specifically tests wire policy.
        first_len, = struct.unpack_from("<Q", data, RECORD_START+8)
        second = RECORD_START+16+first_len
        body = data[HEADER:RECORD_START]+struct.pack("<dQ",-.25,4)+b"\0"*4+data[second:]
        def archive(version,payload):
            return b"BLACKGEO"+struct.pack("<IQI",version,len(payload),zlib.crc32(payload))+payload
        good_v2=work/"mixed-v2.bgcache"
        good_v2.write_bytes(archive(2,body))
        eager_v2=run(exe,["play",good_v2],0)
        stream_v2=run(exe,["stream-play",good_v2],0)
        assert b"SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in eager_v2
        normalized=lambda value: b"\n".join(line for line in value.splitlines() if not line.startswith(b"STREAM_STATS"))
        assert normalized(eager_v2)==normalized(stream_v2)
        bad_wire=[
            ("v1-empty",archive(1,body)),
            ("v2-all-empty",archive(2,data[HEADER:RECORD_START]+struct.pack("<dQ",-.25,4)+b"\0"*4+struct.pack("<dQ",1.25,4)+b"\0"*4)),
            ("v2-noncanonical-empty",archive(2,data[HEADER:RECORD_START]+struct.pack("<dQ",-.25,5)+b"\0"*5+data[second:])),
            ("v3",archive(3,body)),
        ]
        for name,candidate in bad_wire:
            path=work/(name+".bgcache"); path.write_bytes(candidate)
            run(exe,["inspect",path],1)
            run(exe,["stream-inspect",path],1)
            assert path.read_bytes()==candidate
        # The source inputs are no longer available. A known-good replay must
        # still succeed and yield exactly the original result, byte for byte.
        for sample in ("a.glb", "b.glb"):
            (work / sample).unlink()
        manifest.unlink()
        assert run(exe, ["play", valid], 0) == original_result
        assert normalized(run(exe,["stream-play",valid],0))==normalized(original_result)
        assert normalized(run(exe,["stream-play",good_v2],0))==normalized(eager_v2)
        assert valid.read_bytes() == data
        assert hashlib.sha256(reference.read_bytes()).digest() == reference_hash
        print(f"PASS {count} malformed native cache cases each eager/streaming, {len(bad_wire)} malformed v2 wire cases each; source-free valid v1/v2 replay unchanged")


if __name__ == "__main__":
    main()
