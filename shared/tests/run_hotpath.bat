@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\shared\build\tests" mkdir "%ROOT%\shared\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 /D_CRT_SECURE_NO_WARNINGS "%~dp0test_hotpath.cpp" /Fo"%ROOT%\shared\build\tests\hotpath.obj" /Fe:"%ROOT%\shared\build\tests\hotpath.exe" /link "%ROOT%\shared\build\obj\detours.lib" user32.lib gdi32.lib shell32.lib comctl32.lib dwmapi.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\shared\build\tests\hotpath.exe"
exit /b %ERRORLEVEL%
