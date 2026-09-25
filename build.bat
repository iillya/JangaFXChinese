@echo off
setlocal
if "%~1"=="" goto embergen
if /I "%~1"=="EmberGen" goto embergen
echo %~1 has no validated localization runtime yet. See %~dp0README.md.
exit /b 2
:embergen
call "%~dp0EmberGen\build.bat" --no-pause
exit /b %ERRORLEVEL%
