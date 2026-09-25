"""Build independent, allowlisted Inno installers for the sibling products."""
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ISCC = ROOT.parent / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'
TEMPLATE = ROOT / 'shared/installer/sibling.iss.in'
DIAGNOSTIC_MARKER = b'JangaFXChineseDiagnosticHook\0'


def validate_payload(product, stage):
    hook = stage / 'JangaFXChineseHook.dll'
    launcher = stage / f'{product}ChineseLauncher.exe'
    if not hook.is_file() or not launcher.is_file():
        raise ValueError(f'{product}: staged runtime is incomplete')
    if DIAGNOSTIC_MARKER in hook.read_bytes():
        raise ValueError(f'{product}: diagnostic hook cannot be packaged')

    sources = list((ROOT / 'shared/dictionaries').glob('dictionary_*_zh.json')) + list(
        (ROOT / product / 'source/dictionaries').glob('dictionary_*_zh.json'))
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
    template = TEMPLATE.read_text(encoding='utf-8')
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
        subprocess.run([str(ISCC), str(script)], check=True, cwd=script.parent)
        print(product, 'installer:', output / f'{product}ChineseInstaller.exe')


if __name__ == '__main__':
    main()
