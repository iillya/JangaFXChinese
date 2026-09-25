@echo off
setlocal
set "ROOT=%~dp0"
call "%ROOT%EmberGen\build.bat" --no-pause
if errorlevel 1 exit /b 1
call "%ROOT%shared\build_runtime.bat"
if errorlevel 1 exit /b 1
call "%ROOT%shared\tests\run_compatibility.bat"
if errorlevel 1 exit /b 1
call "%ROOT%shared\tests\run_font_assets.bat"
if errorlevel 1 exit /b 1
call "%ROOT%shared\tests\run_hotpath.bat"
if errorlevel 1 exit /b 1
python "%ROOT%tools\stage_sibling_runtime.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\build_sibling_installers.py"
exit /b %ERRORLEVEL%
