@echo off
setlocal
cd /d "%~dp0"
rem H3.6B-009 opt-in scene-lit height fog.
set "BLACK_ENGINE_H36B_SCENE_LIGHTING=1"
echo Scene sun and ambient now drive the experimental height fog.
call "%~dp0run-black-horizon-height-fog.cmd" %*
endlocal & exit /b %errorlevel%
