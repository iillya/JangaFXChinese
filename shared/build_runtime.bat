@echo off
setlocal
set "ROOT=%~dp0.."
set "SRC=%ROOT%\shared\runtime"
set "OBJ=%ROOT%\shared\build\obj"
set "OUT=%ROOT%\shared\build\out"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%OUT%" mkdir "%OUT%"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W3 /c /EHsc /std:c++17 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fo"%OBJ%\\" "%ROOT%\EmberGen\source\third_party\detours\detours.cpp" "%ROOT%\EmberGen\source\third_party\detours\disasm.cpp" "%ROOT%\EmberGen\source\third_party\detours\modules.cpp"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
lib /nologo /OUT:"%OBJ%\detours.lib" "%OBJ%\detours.obj" "%OBJ%\disasm.obj" "%OBJ%\modules.obj"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
rc /nologo /fo "%OBJ%\menu_controls.res" "%ROOT%\shared\ui\menu_controls.rc"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /LD /EHsc /std:c++17 /utf-8 /D_CRT_SECURE_NO_WARNINGS "%SRC%\jui_hook.cpp" /Fo"%OBJ%\jui_hook.obj" /Fe:"%OUT%\JangaFXChineseHook.dll" /link /IMPLIB:"%OBJ%\jui_hook.lib" "%OBJ%\detours.lib" "%OBJ%\menu_controls.res" user32.lib gdi32.lib shell32.lib comctl32.lib dwmapi.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%SRC%\launcher.cpp" /Fo"%OBJ%\launcher.obj" /Fe:"%OUT%\GeoGenChineseLauncher.exe" /link /SUBSYSTEM:WINDOWS user32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
copy /Y "%OUT%\GeoGenChineseLauncher.exe" "%OUT%\IlluGenChineseLauncher.exe" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
copy /Y "%OUT%\GeoGenChineseLauncher.exe" "%OUT%\LiquiGenChineseLauncher.exe" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /LD /EHsc /std:c++17 /utf-8 "%ROOT%\shared\installer\support.cpp" /Fo"%OBJ%\installer_support.obj" /Fe:"%OUT%\support.dll" /link /IMPLIB:"%OBJ%\installer_support.lib"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
exit /b %ERRORLEVEL%
