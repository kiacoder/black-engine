@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_CLOUD_CELLULAR=1"
echo Experimental VQ004: cellular 3D density and broad scattering approximation.
call "%~dp0run-black-horizon-sky-fog.cmd" %*
endlocal & exit /b %errorlevel%
