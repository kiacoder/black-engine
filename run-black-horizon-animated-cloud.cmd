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
set "BLACK_ENGINE_H36B_LOCAL_DEMO=0"
set "BLACK_ENGINE_H36B_HEIGHT_DEMO=0"
set "BLACK_ENGINE_H36B_CLOUD_DEMO=1"
set "BLACK_ENGINE_H36B_SCENE_LIGHTING=0"
set "BLACK_ENGINE_FRAME_GRAPH=1"
set "BLACK_ENGINE_HDR_SCENE=1"
set "BLACK_ENGINE_HDR_EXPOSURE=4"
set "BLACK_ENGINE_BACKEND=d3d12"
if /i "%~1"=="vulkan" set "BLACK_ENGINE_BACKEND=vulkan"
echo Experimental H3.6B-014 animated lobed 3D cloud, %BLACK_ENGINE_BACKEND%
echo Cloud moves east at 0.8 meters/second. Restart to replay.
echo WASD move, Space/Ctrl vertical, right mouse look.
"build\Release\black_engine.exe"
set "rc=%errorlevel%"
endlocal & exit /b %rc%
