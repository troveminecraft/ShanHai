@echo off
setlocal
if "%~1"=="" (
  echo Drag your world folder onto check-save.cmd.
  pause
  exit /b 2
)
"%~dp0runtime\python\python.exe" -I -B -X utf8 "%~dp0runtime\ports\windows-client\check_world.py" "%~1" --installation "%~dp0."
set result=%errorlevel%
pause
exit /b %result%
