@echo off
setlocal
cd /d "%~dp0"
set BLACK_ENGINE_DEMO=project_horizon
set BLACK_HORIZON_PLAYABLE_REMASTER=1
set BLACK_ENGINE_BACKEND=vulkan
set BLACK_ENGINE_GPU=nvidia
set BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1
start "" "%~dp0build\Release\black_engine.exe"
endlocal
