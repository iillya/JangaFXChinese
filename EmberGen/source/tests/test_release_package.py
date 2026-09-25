"""Validate production payload selection without running an installer."""
import importlib.util
import shutil
import subprocess
import json
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('packager', ROOT / 'source/installer/package_installer.py')
packager = importlib.util.module_from_spec(spec)
spec.loader.exec_module(packager)

entries = packager.payload_entries()
assert len(entries) == 5
assert not any('presentmon' in name.lower() for name, _, _ in entries)
parent = (ROOT / 'build/tests').resolve()
parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='release-check-', dir=parent) as temporary:
    runtime = Path(temporary).resolve()
    assert runtime.is_relative_to(parent) and runtime != parent
    for filename in ('EmberGenChineseHook.dll', 'EmberGenChineseLauncher.exe'):
        shutil.copy2(ROOT / 'build/out' / filename, runtime / filename)
    assert len(packager.payload_entries(runtime)) == 5
    for filename, marker in (
        ('EmberGenChineseHook.dll', b'EmberGenChineseProfileBuild\0'),
        ('EmberGenChineseLauncher.exe', b'EmberGenChineseDiagnosticLauncher\0'),
    ):
        path = runtime / filename
        original = path.read_bytes()
        path.write_bytes(original + marker)
        try:
            packager.payload_entries(runtime)
        except ValueError as error:
            assert 'Diagnostic' in str(error)
        else:
            raise AssertionError('Diagnostic binary accepted: ' + filename)
        path.write_bytes(original)
    dictionaries = runtime / 'translations'
    dictionaries.mkdir()
    (dictionaries / 'only_templates_zh.json').write_text(
        json.dumps({'templates': {'Frame: %d': '帧：%d'}}, ensure_ascii=False), encoding='utf-8')
    subprocess.run([str(ROOT / 'build/tests/launcher.exe'), str(runtime / 'EmberGenChineseHook.dll'),
                    str(runtime / 'isolated-logs')], check=True)
print('PASS: five allowlisted payloads, normal runtime accepted, diagnostic DLL and launcher rejected')
print('PASS: real suspended host accepts a templates-only dictionary')
