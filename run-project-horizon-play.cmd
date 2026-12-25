@echo off
setlocal
set "BLACK_ENGINE_GPU=nvidia"
call "%~dp0run-project-horizon-cumulus.cmd" "%~1" "%~2"
exit /b %ERRORLEVEL%
