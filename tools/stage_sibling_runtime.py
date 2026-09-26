"""Stage tested display-only DLL, launchers and reviewed dictionaries per host."""
from pathlib import Path
import shutil
from stage_dictionaries import stage

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'shared/build/out'


def main():
    for product in ('GeoGen', 'IlluGen', 'LiquiGen'):
        destination = ROOT / product / 'build/out'
        destination.mkdir(parents=True, exist_ok=True)
        for name in ('JangaFXChineseHook.dll', f'{product}ChineseLauncher.exe', 'support.dll'):
            shutil.copy2(SOURCE / name, destination / name)
        print(product, 'staged', stage(product, destination), 'dictionaries')


if __name__ == '__main__':
    main()
