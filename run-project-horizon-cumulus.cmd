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
if not defined BLACK_ENGINE_HORIZON_ROOT set "BLACK_ENGINE_HORIZON_ROOT=%~dp0"
if defined BLACK_ENGINE_HORIZON_EXE goto found
if exist "%~dp0build\Release\black_engine.exe" set "BLACK_ENGINE_HORIZON_EXE=%~dp0build\Release\black_engine.exe"
if not defined BLACK_ENGINE_HORIZON_EXE if exist "%~dp0build\black_engine.exe" set "BLACK_ENGINE_HORIZON_EXE=%~dp0build\black_engine.exe"
if not defined BLACK_ENGINE_HORIZON_EXE if exist "%~dp0..\black-engine-engine-only-build\native\Release\black_engine.exe" set "BLACK_ENGINE_HORIZON_EXE=%~dp0..\black-engine-engine-only-build\native\Release\black_engine.exe"
if not defined BLACK_ENGINE_HORIZON_EXE if exist "%~dp0..\..\Builds\black-engine-engine-only-build\native\Release\black_engine.exe" set "BLACK_ENGINE_HORIZON_EXE=%~dp0..\..\Builds\black-engine-engine-only-build\native\Release\black_engine.exe"
:found
if not defined BLACK_ENGINE_HORIZON_EXE goto missing
if not exist "%BLACK_ENGINE_HORIZON_EXE%" goto missing
if /i "%~1"=="--verify" goto verify
if /i "%~2"=="--verify" goto verify
if /i "%~1"=="--editor" goto editor
if /i "%~2"=="--editor" goto editor
start "" "%BLACK_ENGINE_HORIZON_EXE%"
exit /b %ERRORLEVEL%
:editor
start "" "%BLACK_ENGINE_HORIZON_EXE%" --editor
exit /b %ERRORLEVEL%
:verify
"%BLACK_ENGINE_HORIZON_EXE%" --verify-horizon-assets
exit /b %ERRORLEVEL%
:missing
echo Project Horizon Release build not found. Set BLACK_ENGINE_HORIZON_EXE to the existing black_engine.exe.
exit /b 1
