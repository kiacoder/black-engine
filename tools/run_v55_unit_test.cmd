@echo off
cd /d "%~dp0.." || exit /b 1
python -m py_compile tools\bvg_volume_probe_audit.py tests\test_bvg_volume_probe_audit.py > artifacts\visual_guardian\v55_unit_test.log 2>&1
if errorlevel 1 goto failed
python tests\test_bvg_volume_probe_audit.py >> artifacts\visual_guardian\v55_unit_test.log 2>&1
set rc=%errorlevel%
echo EXIT=%rc%> artifacts\visual_guardian\v55_unit_test_status.txt
exit /b %rc%
:failed
echo PY_COMPILE_FAILED> artifacts\visual_guardian\v55_unit_test_status.txt
exit /b 1
