@echo off
setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "OUT=%ROOT%\shared\build\diagnostic"
if not exist "%OUT%" mkdir "%OUT%"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /LD /EHsc /std:c++17 /utf-8 /D_CRT_SECURE_NO_WARNINGS /DJANGAFX_DIAGNOSTIC_CAPTURE "%ROOT%\shared\runtime\jui_hook.cpp" /Fo"%OUT%\jui_hook.obj" /Fe:"%OUT%\JangaFXChineseHook.dll" /link /IMPLIB:"%OUT%\jui_hook.lib" "%ROOT%\shared\build\obj\detours.lib" "%ROOT%\shared\build\obj\menu_controls.res" user32.lib shell32.lib comctl32.lib dwmapi.lib gdi32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%ROOT%\tools\capture_startup.cpp" /Fo"%OUT%\capture_startup.obj" /Fe:"%OUT%\capture_startup.exe" /link user32.lib
exit /b %ERRORLEVEL%
