@echo off
setlocal
set "ROOT=%~dp0"
call "%ROOT%EmberGen\source\tools\build_runtime.bat" --runtime-only
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\build_runtime.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_startup_support.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_shared_dictionary.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_exception_report.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_matching.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%EmberGen\source\tests\run_localization_tests.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%EmberGen\source\tests\run_compatibility_tests.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%EmberGen\source\tests\run_menu_tests.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%EmberGen\source\tests\run_launcher_tests.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_compatibility.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_font_assets.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_hotpath.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_recent_glyphs.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_glyph_batch_adapters.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_atlas_pages.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_dictionary_stage.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_formal_dictionary.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_dictionary_migration.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%tools\stage_sibling_runtime.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%shared\tests\run_runtime.bat"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_install_target.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_installer_payload.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%EmberGen\source\tests\test_release_package.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
call "%ROOT%EmberGen\source\tools\build_installer.bat" --package-only
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%tools\build_sibling_installers.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%tools\audit_release_dictionaries.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%tools\build_suite_installer.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_product_installers.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%ROOT%shared\tests\test_suite_installer.py"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
exit /b 0
