@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_FAST_PLANETARY=1"
echo Experimental VQ016: budgeted planetary cloud march and sunlight reuse.
call "%~dp0run-black-horizon-planetary-clouds.cmd" %*
endlocal & exit /b %errorlevel%
