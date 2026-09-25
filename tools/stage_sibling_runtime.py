"""Stage tested display-only DLL, launchers and reviewed dictionaries per host."""
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'shared/build/out'
COMMON = ROOT / 'shared/dictionaries'


def main():
    for product in ('GeoGen', 'IlluGen', 'LiquiGen'):
        destination = ROOT / product / 'build/out'
        translations = destination / 'translations'
        translations.mkdir(parents=True, exist_ok=True)
        for name in ('JangaFXChineseHook.dll', f'{product}ChineseLauncher.exe'):
            shutil.copy2(SOURCE / name, destination / name)
        sources = list(COMMON.glob('dictionary_*_zh.json')) + list(
            (ROOT / product / 'source/dictionaries').glob('dictionary_*_zh.json'))
        names = [path.name.casefold() for path in sources]
        if len(names) != len(set(names)):
            raise ValueError(f'{product}: duplicate dictionary filenames')
        for path in translations.glob('*_zh.json'):
            path.unlink()  # Only this product's generated staging directory.
        for path in sorted(sources):
            shutil.copy2(path, translations / path.name)
        print(product, 'staged', len(list(translations.glob('*_zh.json'))), 'dictionaries')


if __name__ == '__main__':
    main()
