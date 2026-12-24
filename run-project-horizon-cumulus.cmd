@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_DEMO=project_horizon"
set "BLACK_ENGINE_BACKEND=vulkan"
if /i "%~1"=="d3d12" set "BLACK_ENGINE_BACKEND=d3d12"
if /i "%BLACK_ENGINE_BACKEND%"=="d3d12" if not defined BLACK_ENGINE_D3D12_OFFLINE_SHADERS set "BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1"
set "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1"
set "BLACK_HORIZON_CLOUDS_OFF="
set "BLACK_HORIZON_CLOUDS_CAPTURE="
if not defined BLACK_ENGINE_HORIZON_EXE set "BLACK_ENGINE_HORIZON_EXE=%~dp0build\Release\black_engine.exe"
if not exist "%BLACK_ENGINE_HORIZON_EXE%" set "BLACK_ENGINE_HORIZON_EXE=%~dp0..\black-engine-ahura-horizon-sky-build\Release\black_engine.exe"
if not exist "%BLACK_ENGINE_HORIZON_EXE%" (
  echo Project Horizon Release build not found.
  exit /b 1
)
start "" "%BLACK_ENGINE_HORIZON_EXE%"
endlocal
