@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_H36B_PLANETARY_DEMO=1"
set "BLACK_ENGINE_H36B_SKY_FOG=1"
echo Experimental VQ015 planetary cloud shell with sunlight and height fog.
echo 1: below clouds, 2: inside clouds, 3: above clouds. Shift: fast flight.
call "%~dp0run-black-horizon-animated-cloud.cmd" %*
endlocal & exit /b %errorlevel%
