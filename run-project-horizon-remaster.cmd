@echo off
setlocal
set "BLACK_ENGINE_GPU=nvidia"
set "BLACK_HORIZON_PLAYABLE_REMASTER=1"
call "%~dp0run-project-horizon-cumulus.cmd" "%~1" "%~2"
exit /b %ERRORLEVEL%
