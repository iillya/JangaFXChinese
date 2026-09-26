@echo off
setlocal
if "%EMBERGEN_PROFILE_BUILD%"=="1" (
    if not defined EMBERGEN_BUILD_OUT (
        echo Diagnostic builds require a separate EMBERGEN_BUILD_OUT directory.
        exit /b 1
    )
    if /I not "%~1"=="--runtime-only" (
        echo Diagnostic builds require --runtime-only; they cannot be packaged.
        exit /b 1
    )
)
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "SRC=%ROOT%\source"
set "OUT=%ROOT%\build\out"
if defined EMBERGEN_BUILD_OUT set "OUT=%EMBERGEN_BUILD_OUT%"
set "OBJ=%ROOT%\build\obj"
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OUT%\translations" mkdir "%OUT%\translations"
if "%EMBERGEN_PROFILE_BUILD%"=="1" (
    copy /Y "%ROOT%\build\benchmark\tools\PresentMon-2.6.0-x64.exe" "%OUT%\PresentMon.exe" >nul
    if errorlevel 1 exit /b 1
    if not errorlevel 0 exit /b 1
)
python "%ROOT%\..\tools\stage_dictionaries.py" EmberGen "%OUT%"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not exist "%OBJ%\detours" mkdir "%OBJ%\detours"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W3 /c /EHsc /std:c++17 /Zc:gotoScope- /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fo"%OBJ%\detours\\" "%SRC%\third_party\detours\detours.cpp" "%SRC%\third_party\detours\disasm.cpp" "%SRC%\third_party\detours\modules.cpp"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
lib /nologo /OUT:"%OBJ%\detours.lib" "%OBJ%\detours\*.obj"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
rc /nologo /fo "%OBJ%\menu_controls.res" "%ROOT%\..\shared\ui\menu_controls.rc"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "PROFILE_DEFINE="
if "%EMBERGEN_PROFILE_BUILD%"=="1" set "PROFILE_DEFINE=/DEMBERGEN_PROFILE_BUILD"
cl /nologo /O2 /MT /W4 /WX /LD /EHsc /std:c++17 /utf-8 %PROFILE_DEFINE% "%SRC%\core\hook.cpp" /Fo"%OBJ%\hook.obj" /Fe:"%OUT%\EmberGenChineseHook.dll" /link /IMPLIB:"%OBJ%\hook.lib" "%OBJ%\detours.lib" "%OBJ%\menu_controls.res" user32.lib gdi32.lib shell32.lib comctl32.lib dwmapi.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 %PROFILE_DEFINE% "%SRC%\core\launcher.cpp" /Fo"%OBJ%\launcher.obj" /Fe:"%OUT%\EmberGenChineseLauncher.exe" /link /SUBSYSTEM:WINDOWS user32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if /I "%~1"=="--runtime-only" exit /b 0
if defined EMBERGEN_BUILD_OUT exit /b 0
call "%~dp0build_installer.bat" --package-only
exit /b %ERRORLEVEL%

