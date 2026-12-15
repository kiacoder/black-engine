@echo off
cd /d C:\Users\kiacoder\black-engine
python tools\run_v56_shadow_geometry.py --report artifacts\visual_guardian\v54_chart50_current_candidate_quality\report.json --root artifacts\project-horizon --manifest artifacts\project-horizon\scenes\v63_operations_repaired\scene.txt --samples 64 --output artifacts\visual_guardian\v56_lfx_shadow_geometry_64_v4.json > artifacts\visual_guardian\v56_lfx_shadow_geometry_64_v4.log 2>&1
exit /b %errorlevel%
