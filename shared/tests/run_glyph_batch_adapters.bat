@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\shared\build\tests" mkdir "%ROOT%\shared\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
for %%A in (JUI EMBERGEN) do (
    cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 /DTEST_%%A_ADAPTER "%~dp0test_glyph_batch_adapter.cpp" /Fo"%ROOT%\shared\build\tests\batch_%%A.obj" /Fe:"%ROOT%\shared\build\tests\batch_%%A.exe" /link "%ROOT%\shared\build\obj\detours.lib" user32.lib gdi32.lib shell32.lib comctl32.lib dwmapi.lib
    if errorlevel 1 exit /b 1
    if not errorlevel 0 exit /b 1
    "%ROOT%\shared\build\tests\batch_%%A.exe"
    if errorlevel 1 exit /b 1
    if not errorlevel 0 exit /b 1
)
exit /b 0
