@echo off
setlocal
"%~dp0runtime\python\python.exe" -I -B -X utf8 "%~dp0save-tools\save_world.py" %*
exit /b %errorlevel%
