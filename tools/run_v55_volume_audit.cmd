@echo off
cd /d C:\Users\kiacoder\black-engine
python tools\bvg_volume_probe_audit.py artifacts\visual_guardian\v54_chart50_current_candidate\capture artifacts\visual_guardian\v54_chart50_current_gi_zero\capture artifacts\visual_guardian\v55_current_contact_path_audit.json artifacts\visual_guardian\v54_chart50_current_contact_input.json artifacts\project-horizon\analysis\gi_quality_v31_operations_repaired\tight.field --surface artifacts\project-horizon\analysis\gi_quality_v31_operations_repaired\surface_mesh_refined_v54_chart50.field --resolution 1080p --output artifacts\visual_guardian\v55_volume_probe_audit.json > artifacts\visual_guardian\v55_volume_probe_audit.log 2>&1
exit /b %errorlevel%
