@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_DENSITY_CACHE=1"
echo Experimental VQ010: cached 192 cubed cumulus density.
call "%~dp0run-black-horizon-fast-cumulus.cmd" %*
endlocal & exit /b %errorlevel%
