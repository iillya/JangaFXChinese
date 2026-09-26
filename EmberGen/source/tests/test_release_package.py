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
expected_dictionaries = {f"translations\\{path.name}" for path in (ROOT / 'source/dictionaries').glob('*_zh.json')}
assert {name for name, _, _ in entries if name.startswith('translations\\')} == expected_dictionaries
assert len(entries) == len(expected_dictionaries) + 2
assert not any('presentmon' in name.lower() for name, _, _ in entries)
parent = (ROOT / 'build/tests').resolve()
parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='release-check-', dir=parent) as temporary:
    runtime = Path(temporary).resolve()
    assert runtime.is_relative_to(parent) and runtime != parent
    for filename in ('EmberGenChineseHook.dll', 'EmberGenChineseLauncher.exe'):
        shutil.copy2(ROOT / 'build/out' / filename, runtime / filename)
    assert len(packager.payload_entries(runtime)) == len(entries)
    # A new suffix-matching dictionary must not require a manual manifest edit.
    original_root = packager.ROOT
    fixture = runtime / 'fixture'
    cfg = json.loads((packager.HERE / 'installer_product.json').read_text(encoding='utf-8'))
    # Include auto-discovered suffix dictionaries as well as config entries.
    for _, source, _ in entries:
        relative = source.relative_to(original_root)
        target = fixture / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    extra = fixture / 'source/dictionaries/custom_zh.json'
    extra.write_text('{"translations":{"Custom":"自定义"}}', encoding='utf-8')
    try:
        packager.ROOT = fixture
        discovered = packager.payload_entries()
        assert 'translations\\custom_zh.json' in {name for name, _, _ in discovered}
        assert len(discovered) == len(entries) + 1
    finally:
        packager.ROOT = original_root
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
print('PASS: all release dictionaries packaged, normal runtime accepted, diagnostic DLL and launcher rejected')
print('PASS: real suspended host accepts a templates-only dictionary')
