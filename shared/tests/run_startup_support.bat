@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not exist "%ROOT%\shared\build\tests" mkdir "%ROOT%\shared\build\tests"
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%~dp0test_startup_support.cpp" /Fo"%ROOT%\shared\build\tests\test_startup_support.obj" /Fe:"%ROOT%\shared\build\tests\test_startup_support.exe"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\shared\build\tests\test_startup_support.exe"
exit /b %ERRORLEVEL%
