"""Compile the real product scripts with isolated IDs; close only our test children."""
import importlib.util
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import build_suite_installer as suite


def absolute_includes(text, original):
    def include(match):
        path = (original.parent / match.group(1)).resolve()
        assert path.is_relative_to(ROOT)
        return '#include "' + str(path) + '"'
    return re.sub(r'#include "([^"]+)"', include, text)


def compile_fixture(product, folder):
    identifier = product + 'Chinese.Inno.ForceFixture.' + uuid.uuid4().hex
    if product == 'EmberGen':
        original = ROOT / 'EmberGen/source/installer/EmberGenChinese.iss'
        spec = importlib.util.spec_from_file_location('ember_package', original.parent / 'package_installer.py')
        packer = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(packer)
        files, code = packer.includes(packer.payload_entries())
        (folder / 'payload.iss').write_text(files, encoding='utf-8-sig')
        (folder / 'code.iss').write_text(code, encoding='utf-8-sig')
        text = original.read_text(encoding='utf-8-sig').replace(
            '#define ProductId "EmberGenChinese.Inno.IsolatedTests"', '#define ProductId "' + identifier + '"')
        text = text.replace('SetupIconFile=EmberGen.ico', 'SetupIconFile=' + str(original.parent / 'EmberGen.ico'))
        definitions = ['/DTestMode=1', '/DPackageVersion=' + suite.VERSION, '/DPackageOutput=' + str(folder),
                       '/DPayloadInclude=' + str(folder / 'payload.iss'), '/DPayloadCode=' + str(folder / 'code.iss'),
                       '/DSupportDll=' + str(ROOT / 'EmberGen/build/inno/support.dll')]
        filename = 'EmberGenChineseInstaller.exe'
    else:
        original = ROOT / product / 'build/installer/setup.iss'
        text = original.read_text(encoding='utf-8-sig').replace(
            '#define ProductId Product + "Chinese.Inno"', '#define ProductId "' + identifier + '"')
        text = text.replace('PrivilegesRequired=admin', 'PrivilegesRequired=lowest')
        text = re.sub(r'#define OutputRoot "[^"]+"', '#define OutputRoot "' + folder.as_posix() + '"', text)
        definitions = ['/DPackageVersion=' + suite.VERSION, '/DTestMode=1']
        filename = product + 'Chinese-v' + suite.VERSION + '-Setup.exe'
    text = absolute_includes(text, original)
    script = folder / 'fixture.iss'
    script.write_text(text, encoding='utf-8-sig')
    subprocess.run([str(suite.ISCC), '/DCurrentDictionaryNames=;dictionary_zh.json;', *definitions, str(script)],
                   check=True, stdout=subprocess.DEVNULL)
    return folder / filename


def main():
    parent = ROOT / 'shared/build/tests'
    with tempfile.TemporaryDirectory(prefix='force-product-', dir=parent) as temporary:
        fixture = Path(temporary).resolve()
        assert fixture.is_relative_to(parent.resolve())
        for product in suite.PRODUCTS:
            folder = fixture / product
            folder.mkdir()
            installer = compile_fixture(product, folder)
            host = folder / (product + '.exe')
            shutil.copy2(parent / 'test_startup_support.exe', host)
            before = suite.digest(host)
            child = subprocess.Popen([str(host)], creationflags=0x4 | 0x08000000)
            flags = ['/SP-', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/TASKS=', '/DIR=' + str(folder)]
            try:
                installed = subprocess.run([str(installer), *flags, '/LOG=' + str(folder / 'fresh.log')], timeout=45)
                assert installed.returncode == 0 and child.poll() is None, product
            finally:
                if child.poll() is None: child.terminate()
                child.wait(timeout=5)
            target = folder / 'ChineseLauncher'
            launcher = target / f'{product}ChineseLauncher.exe'
            shutil.copy2(parent / 'test_startup_support.exe', launcher)
            locked_child = subprocess.Popen([str(launcher)], creationflags=0x4 | 0x08000000)
            try:
                refusal = subprocess.run([str(installer), *flags, '/LOG=' + str(folder / 'refused.log')], timeout=45)
                assert refusal.returncode != 0 and locked_child.poll() is None, product
                upgraded = subprocess.run([str(installer), *flags, '/FORCEINSTALL', '/LOG=' + str(folder / 'forced.log')], timeout=45)
                assert upgraded.returncode == 0, (product, upgraded.returncode)
                assert locked_child.wait(timeout=5) != 0
            finally:
                if locked_child.poll() is None: locked_child.terminate()
                locked_child.wait(timeout=5)
            try:
                assert suite.digest(host) == before
                target = folder / 'ChineseLauncher'
                dictionary = target / 'translations/dictionary_zh.json'
                assert suite.digest(dictionary) == suite.digest(ROOT / 'shared/dictionaries/dictionary_zh.json')
                manifest = json.loads((ROOT / product / 'dist/release-manifest.json').read_text(encoding='utf-8'))
                for entry in manifest['payload']:
                    assert suite.digest(target / entry['name']) == entry['sha256'], (product, entry['name'])
                suite_manifest = json.loads((ROOT / 'dist/release-manifest.json').read_text(encoding='utf-8'))
                estimate = next(item['installed_size_estimate'] for item in suite_manifest['packages'] if item['product'] == product)
                installed_bytes = sum(path.stat().st_size for path in target.rglob('*') if path.is_file())
                assert estimate >= installed_bytes, (product, estimate, installed_bytes)
                print('SIZE:', product, 'estimate=', estimate, 'installed=', installed_bytes)
                # Also check normal reinstall and the unchanged uninstall guard.
                subprocess.run([str(installer), *flags], check=True, timeout=45)
            finally:
                uninstaller = target / '.inno/unins000.exe'
                subprocess.run([str(uninstaller), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'], check=True, timeout=45)
                for _ in range(100):
                    if not target.exists(): break
                    time.sleep(0.05)
                assert not target.exists() and suite.digest(host) == before, product
            print('PASS:', product, 'running original, locked launcher refusal, force install, payload hashes and uninstall')


if __name__ == '__main__':
    main()
