@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_FAST_SOLAR=1"
echo Experimental VQ006: 12 solar samples, unchanged 64 view samples.
call "%~dp0run-black-horizon-cumulus-cloud.cmd" %*
endlocal & exit /b %errorlevel%
