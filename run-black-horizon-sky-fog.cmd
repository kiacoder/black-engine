@echo off
setlocal
cd /d "%~dp0"
rem Epic-documented height fog lower-hemisphere approach, original implementation.
set "BLACK_ENGINE_H36B_SKY_FOG=1"
echo Black-Horizon: sky-lit exponential height fog with animated 3D cloud.
call "%~dp0run-black-horizon-animated-cloud.cmd" %*
endlocal & exit /b %errorlevel%
