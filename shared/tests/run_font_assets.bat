@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not exist "%ROOT%\shared\build\tests" mkdir "%ROOT%\shared\build\tests"
cl /nologo /O2 /W4 /WX /EHsc /std:c++17 /utf-8 "%~dp0test_font_assets.cpp" /Fo"%ROOT%\shared\build\tests\test_font_assets.obj" /Fe:"%ROOT%\shared\build\tests\test_font_assets.exe" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\shared\build\tests\test_font_assets.exe" "C:\Program Files\JangaFX\GeoGen\GeoGen.exe" "C:\Program Files\JangaFX\IlluGen\IlluGen.exe" "C:\Program Files\JangaFX\LiquiGen\LiquiGen.exe"
exit /b %ERRORLEVEL%
