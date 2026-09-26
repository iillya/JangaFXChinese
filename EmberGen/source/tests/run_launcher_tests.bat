@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%~dp0test_launcher.cpp" /Fo"%ROOT%\build\tests\launcher.obj" /Fe:"%ROOT%\build\tests\launcher.exe" /link user32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\launcher.exe" "%ROOT%\build\out\EmberGenChineseHook.dll" "%ROOT%\build\tests\startup-profile"
exit /b %ERRORLEVEL%
