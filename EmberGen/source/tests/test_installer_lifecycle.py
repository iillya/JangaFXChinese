"""Install, upgrade and uninstall the isolated test package in a disposable host.
Never runs the production installer or writes into the real EmberGen directory.
"""
import hashlib
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    manifest = json.loads((ROOT / 'build/inno/test-manifest.json').read_text(encoding='utf-8'))
    assert manifest['test_mode'] is True
    installer = Path(manifest['installer']).resolve()
    assert installer.is_relative_to(ROOT / 'build/inno/test-package')
    assert digest(installer) == manifest['sha256']
    target = ROOT / 'build/inno/audit-host'
    target.mkdir(parents=True, exist_ok=True)
    assert target.resolve() == target and not (target / 'ChineseLauncher').exists()
    host = target / 'EmberGen.exe'
    shutil.copy2(Path('C:/Program Files/JangaFX/EmberGen/EmberGen.exe'), host)
    before = digest(host)
    for phase in ('install', 'upgrade'):
        subprocess.run([str(installer), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
                        '/DIR=' + str(target), '/LOG=' + str(target / (phase + '.log'))], check=True)
        for item in manifest['payload']:
            assert digest(target / 'ChineseLauncher' / item['name']) == item['sha256'], item['name']
        assert digest(host) == before
        translations = target / 'ChineseLauncher/translations'
        if phase == 'install':
            (translations / 'dictionary_ui_zh.json').write_text('old official dictionary', encoding='utf-8')
            (translations / 'custom_zh.json').write_text('user dictionary', encoding='utf-8')
        else:
            assert not (translations / 'dictionary_ui_zh.json').exists()
            assert (translations / 'custom_zh.json').read_text(encoding='utf-8') == 'user dictionary'
            backups = list((target / 'ChineseLauncher/.inno/backups').rglob('dictionary_ui_zh.json'))
            assert len(backups) == 1 and backups[0].read_text(encoding='utf-8') == 'old official dictionary'
    uninstaller = target / 'ChineseLauncher/.inno/unins000.exe'
    subprocess.run([str(uninstaller), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
                    '/LOG=' + str(target / 'uninstall.log')], check=True)
    # Inno's temporary uninstaller helper may outlive the initial executable.
    import time
    for _ in range(100):
        if not (target / 'ChineseLauncher').exists(): break
        time.sleep(0.1)
    assert not (target / 'ChineseLauncher').exists()
    assert digest(host) == before
    print('PASS: isolated install + upgrade + payload hashes + uninstall; host unchanged')


if __name__ == '__main__':
    main()
