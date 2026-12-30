@echo off
setlocal
call "%~dp0run-project-horizon-cumulus.cmd" "%~1" "%~2"
exit /b %ERRORLEVEL%
