@echo off
setlocal
cd /d "%~dp0"
if not exist "build\Release\black_engine.exe" (
  echo Black Engine Release build not found.
  exit /b 1
)
set "BLACK_ENGINE_DEMO=horizon"
set "BLACK_ENGINE_BLACK_HORIZON=1"
set "BLACK_ENGINE_ATMOSPHERE=1"
set "BLACK_ENGINE_HEIGHT_FOG=0"
set "BLACK_ENGINE_VOLUMETRIC_CLOUDS=0"
set "BLACK_ENGINE_H36B_FOG=1"
set "BLACK_ENGINE_H36B_HEIGHT_DEMO=1"
set "BLACK_ENGINE_FRAME_GRAPH=1"
set "BLACK_ENGINE_HDR_SCENE=1"
set "BLACK_ENGINE_HDR_EXPOSURE=4"
set "BLACK_ENGINE_BACKEND=d3d12"
if /i "%~1"=="vulkan" set "BLACK_ENGINE_BACKEND=vulkan"
echo Experimental H3.6B-008 analytic height fog, %BLACK_ENGINE_BACKEND%
echo Density .04/m, falloff .30/m, reference Y=0m; constant source radiance.
echo Fly upward with Space and downward with Ctrl to compare fog density.
echo WASD move, right mouse look.
"build\Release\black_engine.exe"
set "rc=%errorlevel%"
endlocal & exit /b %rc%
