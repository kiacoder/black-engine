@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_ASYNC_DENSITY_CACHE=1"
echo Experimental VQ009: worker-thread cloud density generation.
call "%~dp0run-black-horizon-cached-cumulus.cmd" %*
endlocal & exit /b %errorlevel%
