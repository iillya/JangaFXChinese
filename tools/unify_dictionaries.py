"""Consolidate each product's translations and templates without losing entries."""
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen')


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate JSON key: {key!r}')
        result[key] = value
    return result


def merge(paths, product):
    result = {'id': product.lower() + '-chinese', 'language': 'zh-CN',
              'translations': {}, 'templates': {}}
    for path in paths:
        data = json.loads(path.read_text(encoding='utf-8-sig'), object_pairs_hook=unique)
        if data.get('language') != 'zh-CN':
            raise ValueError(f'Unexpected dictionary language: {path}')
        for kind in ('translations', 'templates'):
            items = data.get(kind, {})
            if not isinstance(items, dict):
                raise ValueError(f'Invalid {kind}: {path}')
            for key, value in items.items():
                if not isinstance(key, str) or not key or not isinstance(value, str):
                    raise ValueError(f'Invalid entry: {path}')
                previous = result[kind].get(key)
                if previous is not None and previous != value:
                    raise ValueError(f'{product}: conflicting {kind}: {key!r}')
                result[kind][key] = value
    result['translations'] = dict(sorted(result['translations'].items()))
    if result['templates']:
        result['templates'] = dict(sorted(result['templates'].items()))
    else:
        result.pop('templates')
    return result


def main():
    archive = ROOT / 'shared/build/archive/dictionaries-before-unify-20260926'
    common = sorted((ROOT / 'shared/dictionaries').glob('*_zh.json'))
    plans = []
    for product in PRODUCTS:
        folder = ROOT / product / 'source/dictionaries'
        own = sorted(folder.glob('*_zh.json'))
        paths = own + (common if product != 'EmberGen' else [])
        if not paths:
            raise ValueError(f'{product}: missing dictionary')
        plans.append((product, folder, own, merge(paths, product)))
    # Validate all products and create complete backups before any replacement.
    for product, _, paths, _ in plans:
        backup = archive / product
        backup.mkdir(parents=True, exist_ok=True)
        for path in paths:
            if not (backup / path.name).exists():
                shutil.copy2(path, backup / path.name)
    (archive / 'shared').mkdir(parents=True, exist_ok=True)
    for path in common:
        if not (archive / 'shared' / path.name).exists():
            shutil.copy2(path, archive / 'shared' / path.name)
    report = {}
    for product, folder, paths, document in plans:
        target = folder / 'dictionary_zh.json'
        temporary = folder / 'dictionary_zh.json.tmp'
        temporary.write_text(json.dumps(document, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
        if json.loads(temporary.read_text(encoding='utf-8')) != document:
            raise ValueError('Dictionary write verification failed')
        temporary.replace(target)
        for path in paths:
            if path != target:
                path.unlink()
        report[product] = {'source_files': len(paths)+(len(common) if product != 'EmberGen' else 0),
                           'translations': len(document['translations']),
                           'templates': len(document.get('templates', {})), 'missing': 0, 'changed': 0}
        print(product, report[product])
    # Shared translations are now embedded in each sibling's sole dictionary.
    for path in common:
        path.unlink()
    (archive / 'merge-report.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
