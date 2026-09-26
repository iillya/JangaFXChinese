@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not exist "%ROOT%\shared\build\tests" mkdir "%ROOT%\shared\build\tests"
set "LOCALAPPDATA=%ROOT%\shared\build\tests\localappdata"
if not exist "%LOCALAPPDATA%" mkdir "%LOCALAPPDATA%"
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%~dp0test_runtime.cpp" /Fo"%ROOT%\shared\build\tests\test_runtime.obj" /Fe:"%ROOT%\shared\build\tests\test_runtime.exe" /link user32.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
for %%P in (GeoGen IlluGen LiquiGen) do (
  "%ROOT%\shared\build\tests\test_runtime.exe" "C:\Program Files\JangaFX\%%P\%%P.exe" "%ROOT%\%%P\build\out\JangaFXChineseHook.dll"
  if errorlevel 1 exit /b 1
  if not errorlevel 0 exit /b 1
)
exit /b 0
