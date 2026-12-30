@echo off
setlocal
cd /d "%~dp0"
if not exist "build\Release\black_engine.exe" (
  echo Black Engine Release build not found.
  echo Build it first with: cmake --build build --config Release --target black_engine
  exit /b 1
)
set "BLACK_ENGINE_DEMO=horizon"
set "BLACK_ENGINE_BLACK_HORIZON=1"
set "BLACK_ENGINE_ATMOSPHERE=1"
rem H3.6A: separate HDR exponential-height fog and volume cloud preview.
set "BLACK_ENGINE_HEIGHT_FOG=1"
set "BLACK_ENGINE_VOLUMETRIC_CLOUDS=1"
set "BLACK_ENGINE_FRAME_GRAPH=1"
set "BLACK_ENGINE_HDR_SCENE=1"
set "BLACK_ENGINE_HDR_EXPOSURE=4"
set "BLACK_ENGINE_BACKEND=d3d12"
set "BLACK_ENGINE_AERIAL_WORLD_SCALE="
if /i "%~1"=="vulkan" set "BLACK_ENGINE_BACKEND=vulkan"
if /i "%~2"=="vulkan" set "BLACK_ENGINE_BACKEND=vulkan"
if /i "%~1"=="aerial" set "BLACK_ENGINE_AERIAL_WORLD_SCALE=2500"
if /i "%~2"=="aerial" set "BLACK_ENGINE_AERIAL_WORLD_SCALE=2500"
for %%F in (%*) do (
  if /i "%%~F"=="nofog" set "BLACK_ENGINE_HEIGHT_FOG=0"
  if /i "%%~F"=="noclouds" set "BLACK_ENGINE_VOLUMETRIC_CLOUDS=0"
)
echo Starting interactive Black-Horizon [%BLACK_ENGINE_BACKEND%]...
echo H3.6A fog: %BLACK_ENGINE_HEIGHT_FOG%  clouds: %BLACK_ENGINE_VOLUMETRIC_CLOUDS%
echo F: toggle fog   C: toggle clouds   Compare: nofog / noclouds arguments
if defined BLACK_ENGINE_AERIAL_WORLD_SCALE echo H3.5B local aerial preview ON: %BLACK_ENGINE_AERIAL_WORLD_SCALE% physical metres per world-unit (visual scale, not full volumetric atmosphere)
echo WASD: move   Space/Ctrl: rise/fall   Right mouse: look
echo T: toggle look   Esc: release mouse   L: compatibility mouse
"build\Release\black_engine.exe"
set "rc=%errorlevel%"
if not "%rc%"=="0" echo Black Engine exited with error code %rc%.
endlocal & exit /b %rc%
