@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
rc /nologo /fo "%ROOT%\build\tests\menu_controls.res" "%ROOT%\source\ui\menu_controls.rc"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /W4 /WX /MT /EHsc /std:c++17 /utf-8 "%~dp0test_menu_controls.cpp" /Fo"%ROOT%\build\tests\menu_controls.obj" /Fe:"%ROOT%\build\tests\menu_controls.exe" /link "%ROOT%\build\tests\menu_controls.res" user32.lib comctl32.lib dwmapi.lib gdi32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\menu_controls.exe"
exit /b %ERRORLEVEL%

