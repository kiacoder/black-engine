from pathlib import Path
p=Path(__file__).resolve().parents[1]/"tests"
s=(p/"black_horizon_gi_scene_gpu_tests.cpp").read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
rep("h[3]!=16+4096*12","h[3]<28||h[3]>16+16384*12||(h[3]-16)%12!=0")
rep("queries[0]!=4096","queries[0]!=(h[3]-16)/12")
rep('image<<"P6\\n64 64\\n255\\n"','image<<"P6\\n"<<count<<" 1\\n255\\n"')
(p/"black_horizon_gi_adaptive_gpu_tests.cpp").write_text(s,encoding="utf-8",newline="\n")
