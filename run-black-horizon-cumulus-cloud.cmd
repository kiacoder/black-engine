@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_CLOUD_CUMULUS=1"
echo Experimental VQ005: rising cumulus morphology and brighter cloud lighting.
call "%~dp0run-black-horizon-sky-fog.cmd" %*
endlocal & exit /b %errorlevel%
