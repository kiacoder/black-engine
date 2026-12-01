from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_adaptive_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1
    s=s.replace(a,b)
rep("h[3]>16+16384*12","h[3]>16+65536*12")
rep("params[0]!=108","params[0]!=630")
rep("queries[3]!=18","queries[3]!=105")
(p/"black_horizon_gi_room_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
