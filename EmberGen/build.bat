@echo off
setlocal
call "%~dp0source\tools\build_runtime.bat"
set "RESULT=%ERRORLEVEL%"
if /I not "%~1"=="--no-pause" pause
exit /b %RESULT%
