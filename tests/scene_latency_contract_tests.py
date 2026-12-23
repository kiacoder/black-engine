#!/usr/bin/env python3
"""Functional profiling contract: portable tests, not hardware thresholds."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from qualify_scene_latency import validate_log

class Contract(unittest.TestCase):
    def test_percentiles(self):
        def read(s):
            return validate_log(s,"PASS",("cpu_sample",),100)
        self.assertEqual(read("TIMING cpu_sample count=100 p50_ms=0.1 p99_ms=0.2 max_ms=0.3\nPASS")["cpu_sample"]["count"],100)
        for text in ("count=99 p50_ms=0.1 p99_ms=0.2 max_ms=0.3","count=100 p50_ms=0.3 p99_ms=0.2 max_ms=0.3","count=100","count=100 p50_ms=nan p99_ms=0.2 max_ms=0.3"):
            with self.assertRaises((ValueError,TypeError)):
                read("TIMING cpu_sample "+text+"\nPASS")
    def test_gpu_count(self):
        for count,serials in ((89,100),(95,99),(101,100)):
            with self.assertRaises(ValueError):
                validate_log(f"TIMING gpu_timestamp count={count} p50_ms=1 p99_ms=2 max_ms=3\nPASS gpu_samples={count} measured_serials={serials}","PASS",("gpu_timestamp",),100,True)

def main():
    p=argparse.ArgumentParser()
    for arg in ("cache","cook","player"):
        p.add_argument("--"+arg,type=Path,required=True)
    a=p.parse_args()
    outcome=unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Contract))
    if not outcome.wasSuccessful():return 1
    def run(exe,args,expected=0):
        proc=subprocess.run([str(exe.resolve()),*map(str,args)],capture_output=True,text=True,timeout=60)
        if proc.returncode!=expected:raise RuntimeError(proc.stdout+proc.stderr)
        return proc.stdout
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);src=ROOT/"tests/assets/interchange_corpus/khronos/Box/Box.glb"
        (tmp/"a.glb").write_bytes(src.read_bytes());(tmp/"b.glb").write_bytes(src.read_bytes())
        m=tmp/"sequence.tsv";m.write_text("BLACK_GEOMETRY_CACHE_V1\nexplicit\n0\ta.glb\n1\tb.glb\n",encoding="ascii")
        cache=tmp/"test.bgcache";run(a.cache,["pack",m,cache])
        char=tmp/"test.bchar";run(a.cook,["cook",ROOT/"tests/assets/interchange_skin/blender_walker.glb",char])
        before=(cache.read_bytes(),char.read_bytes())
        for stream in ([],["--stream"]):
            validate_log(run(a.cache,["benchmark",cache,100,*stream]),"CACHE_BENCHMARK PASS",("cpu_sample",),100)
        validate_log(run(a.player,[char,"--profile-frames",100]),"CHARACTER_PROFILE PASS",("cpu_deform",),100)
        for count in ("0","99","2001","100x","-100","99999"):
            run(a.cache,["benchmark",cache,count],2);run(a.player,[char,"--profile-frames",count],2)
        run(a.cache,["benchmark",cache,100,"--unknown"],2)
        assert before==(cache.read_bytes(),char.read_bytes())
        assert "SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in run(a.cache,["play",cache])
        assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run(a.player,[char])
    print("PROFILE CONTRACT PASS: 3 valid profiles, 13 refusals, 2 unchanged replays")
    return 0
if __name__=="__main__":raise SystemExit(main())
