@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
rc /nologo /fo "%ROOT%\build\tests\menu_controls.res" "%ROOT%\..\shared\ui\menu_controls.rc"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /W4 /WX /MT /EHsc /std:c++17 /utf-8 "%~dp0test_menu_controls.cpp" /Fo"%ROOT%\build\tests\menu_controls.obj" /Fe:"%ROOT%\build\tests\menu_controls.exe" /link "%ROOT%\build\tests\menu_controls.res" user32.lib comctl32.lib dwmapi.lib gdi32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\menu_controls.exe"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /W4 /WX /MT /EHsc /std:c++17 /utf-8 "%ROOT%\..\shared\tests\test_native_menu.cpp" /Fo"%ROOT%\build\tests\native_menu.obj" /Fe:"%ROOT%\build\tests\native_menu.exe" /link user32.lib shell32.lib comctl32.lib dwmapi.lib gdi32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\native_menu.exe"
exit /b %ERRORLEVEL%

