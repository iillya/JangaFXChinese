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
        for path in (COMMON / 'dictionary_common_zh.json',
                     COMMON / 'dictionary_carryover_zh.json',
                     COMMON / 'dictionary_dynamic_zh.json',
                     ROOT / product / 'source/dictionaries/dictionary_product_zh.json'):
            shutil.copy2(path, translations / path.name)
        for path in (ROOT / product / 'source/dictionaries').glob('dictionary_ui_zh.json'):
            shutil.copy2(path, translations / path.name)
        print(product, 'staged', len(list(translations.glob('*_zh.json'))), 'dictionaries')


if __name__ == '__main__':
    main()
