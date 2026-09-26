@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\shared\build\tests"
if not exist "%OUT%" mkdir "%OUT%"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%~dp0test_exception_report.cpp" /Fo"%OUT%\exception_report.obj" /Fe:"%OUT%\exception_report.exe"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%OUT%\exception_report.exe" "%OUT%\exception-logs"
exit /b %errorlevel%
