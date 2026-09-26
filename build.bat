@echo off
setlocal
if "%~1"=="" goto all
if /I "%~1"=="all" goto all
if /I "%~1"=="EmberGen" goto embergen
if /I "%~1"=="--package-only" goto package
echo Supported options: all, EmberGen, --package-only
exit /b 2
:all
call "%~dp0build_all.bat"
exit /b %ERRORLEVEL%
:package
python "%~dp0tools\build_suite_installer.py"
exit /b %ERRORLEVEL%
:embergen
call "%~dp0EmberGen\build.bat" --no-pause
exit /b %ERRORLEVEL%
