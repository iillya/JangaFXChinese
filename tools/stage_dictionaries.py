"""Stage only current formal dictionaries into a generated product directory."""
import argparse
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen')


def stage(product, output):
    if product not in PRODUCTS:
        raise ValueError('Unsupported product')
    build = (ROOT / product / 'build').resolve()
    destination = (Path(output) / 'translations').resolve()
    if not destination.is_relative_to(build):
        raise ValueError('Dictionary staging must stay inside the product build directory')
    sources = list((ROOT / product / 'source/dictionaries').glob('*_zh.json'))
    if product != 'EmberGen':
        sources += list((ROOT / 'shared/dictionaries').glob('*_zh.json'))
    names = [path.name.casefold() for path in sources]
    if not sources or len(names) != len(set(names)):
        raise ValueError(f'{product}: missing or duplicate dictionary filenames')
    # Validate the entire input list before deleting any old staged file.
    for path in sources:
        if not path.is_file() or path.is_symlink():
            raise ValueError(f'{product}: invalid source dictionary: {path.name}')
    destination.mkdir(parents=True, exist_ok=True)
    for path in destination.glob('*_zh.json'):
        if path.is_file() or path.is_symlink():
            path.unlink()
    for path in sorted(sources):
        shutil.copy2(path, destination / path.name)
    return len(sources)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('product', choices=PRODUCTS)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    print(args.product, 'staged', stage(args.product, args.output), 'dictionaries')
