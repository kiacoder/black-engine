@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_CLOUD_DETAIL=1"
echo Experimental VQ003: multiscale gradient cloud density with sky-lit height fog.
call "%~dp0run-black-horizon-sky-fog.cmd" %*
endlocal & exit /b %errorlevel%
