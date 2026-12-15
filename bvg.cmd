@echo off
python "%~dp0tools\bvg.py" %*
exit /b %errorlevel%
