@echo off
setlocal
set "ROOT=%~dp0"
call "%ROOT%EmberGen\build.bat" --no-pause
if errorlevel 1 exit /b 1
python "%ROOT%tools\scan_products.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\generate_sibling_profiles.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\promote_exact_carryover.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\promote_help_carryover.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\promote_cross_product_manual.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\promote_cross_product_ui.py"
if errorlevel 1 exit /b 1
call "%ROOT%shared\build_runtime.bat"
if errorlevel 1 exit /b 1
python "%ROOT%tools\stage_sibling_runtime.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\extract_host_icon.py"
if errorlevel 1 exit /b 1
python "%ROOT%tools\build_sibling_installers.py"
exit /b %ERRORLEVEL%
