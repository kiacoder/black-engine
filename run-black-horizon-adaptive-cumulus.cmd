@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_ADAPTIVE_MARCH=1"
echo Experimental VQ013: bounded adaptive cloud ray termination.
call "%~dp0run-black-horizon-async-cumulus.cmd" %*
endlocal & exit /b %errorlevel%
