@echo off
setlocal
cd /d "%~dp0"
if not exist "build\Release\black_engine.exe" (
  echo Black Engine Release build not found.
  echo Build it first with: cmake --build build --config Release --target black_engine
  exit /b 1
)
rem H3.6B-006 experimental live depth-aware HDR fog (off by default in engine).
rem Keep H3.6A sky fog/cloud prototype disabled to avoid double-fogging.
set "BLACK_ENGINE_DEMO=horizon"
set "BLACK_ENGINE_BLACK_HORIZON=1"
set "BLACK_ENGINE_ATMOSPHERE=1"
set "BLACK_ENGINE_HEIGHT_FOG=0"
set "BLACK_ENGINE_VOLUMETRIC_CLOUDS=0"
set "BLACK_ENGINE_H36B_FOG=1"
set "BLACK_ENGINE_FRAME_GRAPH=1"
set "BLACK_ENGINE_HDR_SCENE=1"
set "BLACK_ENGINE_HDR_EXPOSURE=4"
set "BLACK_ENGINE_BACKEND=d3d12"
if /i "%~1"=="vulkan" set "BLACK_ENGINE_BACKEND=vulkan"
echo.
echo Black-Horizon H3.6B-006 experimental depth-aware HDR fog
echo GPU backend: %BLACK_ENGINE_BACKEND%
echo New fog: ON. Older H3.6A fog and clouds: OFF.
echo Experimental limitations: simple homogeneous fog, sky depth heuristic.
echo Controls: WASD move, Space/Ctrl vertical, right mouse look.
echo Compare baseline: run-black-horizon.cmd nofog noclouds
echo.
"build\Release\black_engine.exe"
set "rc=%errorlevel%"
if not "%rc%"=="0" echo Black Engine exited with code %rc%.
endlocal & exit /b %rc%
