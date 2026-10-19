"""Build independent, allowlisted Inno installers for the sibling products."""
import json
import hashlib
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
VERSION = (ROOT / 'RELEASE_VERSION').read_text(encoding='ascii').strip()
ISCC = ROOT.parent / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'
TEMPLATE = ROOT / 'shared/installer/sibling.iss.in'
DIAGNOSTIC_MARKER = b'JangaFXChineseDiagnosticHook\0'


def validate_payload(product, stage):
    hook = stage / 'JangaFXChineseHook.dll'
    launcher = stage / f'{product}ChineseLauncher.exe'
    support = stage / 'support.dll'
    if not hook.is_file() or not launcher.is_file() or not support.is_file():
        raise ValueError(f'{product}: staged runtime is incomplete')
    if any(name.encode() + b'\0' not in support.read_bytes() for name in (
            'CheckProductTarget', 'CheckProductTargetEx', 'StopProductProcesses', 'QueryProductProcesses', 'ReportInstallProgress')):
        raise ValueError(f'{product}: installer support export is missing')
    if DIAGNOSTIC_MARKER in hook.read_bytes():
        raise ValueError(f'{product}: diagnostic hook cannot be packaged')

    sources = list((ROOT / 'shared/dictionaries').glob('*_zh.json'))
    expected = {path.name.casefold(): path for path in sources}
    if len(expected) != len(sources):
        raise ValueError(f'{product}: duplicate source dictionary filenames')
    translations = stage / 'translations'
    staged_files = list(translations.glob('*_zh.json'))
    staged = {path.name.casefold(): path for path in staged_files}
    if len(staged) != len(staged_files):
        raise ValueError(f'{product}: duplicate staged dictionary filenames')
    if staged.keys() != expected.keys():
        raise ValueError(f'{product}: staged dictionaries differ from source list')
    for name, source in expected.items():
        if staged[name].read_bytes() != source.read_bytes():
            raise ValueError(f'{product}: stale staged dictionary: {name}')


def main():
    if not ISCC.is_file():
        raise FileNotFoundError(ISCC)
    products = json.loads((ROOT / 'products.json').read_text(encoding='utf-8'))
    template = TEMPLATE.read_text(encoding='utf-8-sig')
    for product in ('GeoGen', 'IlluGen', 'LiquiGen'):
        specification = products[product]
        source = ROOT / product
        validate_payload(product, source / 'build/out')
        output = source / 'dist'
        output.mkdir(exist_ok=True)
        script = source / 'build/installer/setup.iss'
        script.parent.mkdir(parents=True, exist_ok=True)
        text = (template.replace('@@PRODUCT@@', product)
                .replace('@@EXTENSION@@', specification['project_extension'])
                .replace('@@SOURCE_ROOT@@', str(source))
                .replace('@@OUTPUT_ROOT@@', str(output)))
        script.write_text(text, encoding='utf-8-sig')
        current_dictionaries = ';' + ';'.join(path.name.casefold() for path in sorted(
            (source / 'build/out/translations').glob('*_zh.json'))) + ';'
        subprocess.run([str(ISCC), '/DPackageVersion=' + VERSION, '/DCurrentDictionaryNames=' +
                        current_dictionaries.replace("'", "''"), str(script)],
                       check=True, cwd=script.parent)
        installer = output / f'{product}Chinese-v{VERSION}-Setup.exe'
        # Inno's temporary executable can carry an owner-only DACL when built
        # by a sandbox account. Inherit the release directory's normal access.
        subprocess.run(['icacls', str(installer), '/inheritance:e'],
                       check=True, stdout=subprocess.DEVNULL)
        payload = [(f'{product}ChineseLauncher.exe', source / 'build/out' / f'{product}ChineseLauncher.exe'),
                   ('JangaFXChineseHook.dll', source / 'build/out/JangaFXChineseHook.dll'),
                   ('.inno/support.dll', source / 'build/out/support.dll')]
        payload += [('translations/' + path.name, path) for path in sorted(
            (source / 'build/out/translations').glob('*_zh.json'))]
        digest = hashlib.sha256(installer.read_bytes()).hexdigest()
        manifest = {'version': VERSION, 'installer': installer.name, 'sha256': digest,
                    'payload': [{'name': name, 'size': path.stat().st_size, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
                                for name, path in payload]}
        (output / 'release-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        (output / 'SHA256SUMS.txt').write_text(f'{digest}  {installer.name}\n', encoding='utf-8')
        readme = (source / 'README.md').read_text(encoding='utf-8')
        readme = readme.split('\n正式词典在 ', 1)[0].replace('dist/' + installer.name, installer.name)
        (output / 'README.md').write_text(readme.rstrip() + '\n', encoding='utf-8')
        print(product, 'installer:', installer)


if __name__ == '__main__':
    main()
