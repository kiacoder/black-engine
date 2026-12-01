from pathlib import Path
p=Path(__file__).with_name("upgrade_gi_live_fast.py")
s=p.read_text()
exec(s[:s.index('edit("engine/rhi/rhi_vulkan.cpp"')]+s[s.index('edit("tests/project_horizon_manifest_capture.cpp"'):],{"__file__":str(p)})
