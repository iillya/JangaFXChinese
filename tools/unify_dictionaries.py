"""Merge all four products into one file without changing existing translations."""
from collections import Counter, defaultdict
from datetime import datetime
import hashlib
import json
from pathlib import Path
import shutil
from formal_dictionary import PRODUCTS, ROOT, dictionary_path, resolve, unique


def merge(paths, product):
    result = {'id': product.lower() + '-chinese', 'language': 'zh-CN', 'translations': {}, 'templates': {}}
    for path in paths:
        data = json.loads(path.read_text(encoding='utf-8-sig'), object_pairs_hook=unique)
        if data.get('language') != 'zh-CN':
            raise ValueError(f'Invalid dictionary language: {path}')
        for key, value in data.get('translations', {}).items():
            if key and value:
                result['translations'][key] = value
                result['templates'].pop(key, None)
        for key, value in data.get('templates', {}).items():
            if key and value:
                result['templates'][key] = value
    return result


def consolidate(products):
    result = {'id': 'jangafx-chinese', 'language': 'zh-CN', 'schema_version': 2,
              'translations': {}, 'templates': {}, 'products': {p: {} for p in PRODUCTS}}
    for kind in ('translations', 'templates'):
        by_key = defaultdict(dict)
        for product in PRODUCTS:
            for key, value in products[product].get(kind, {}).items():
                if not isinstance(key, str) or not key or not isinstance(value, str) or not value.strip():
                    raise ValueError(f'Invalid {product} entry: {key!r}')
                by_key[key][product] = value
        for key, variants in sorted(by_key.items()):
            # Stable majority default; preserve every product-specific difference.
            default = Counter(variants.values()).most_common(1)[0][0]
            result[kind][key] = default
            for product, value in variants.items():
                if value != default:
                    result['products'][product].setdefault(kind, {})[key] = value
    for product, scope in result['products'].items():
        for key in scope.get('translations', {}):
            if key in products[product].get('templates', {}):
                scope.setdefault('templates', {})[key] = products[product]['templates'][key]
        result['products'][product] = {kind: dict(sorted(values.items())) for kind, values in scope.items()}
        actual = resolve(result, product)
        for kind in ('translations', 'templates'):
            for key, value in products[product].get(kind, {}).items():
                if actual[kind].get(key) != value:
                    raise ValueError(f'Lost {product} {kind}: {key!r}')
    return result


def main():
    target = dictionary_path()
    sources = {p: sorted((ROOT / p / 'source/dictionaries').glob('*_zh.json')) for p in PRODUCTS}
    if not all(sources.values()):
        if target.is_file() and not any(sources.values()):
            print('Already consolidated:', target)
            return
        raise ValueError('Incomplete pre-migration dictionary sources')
    if list(target.parent.glob('*_zh.json')):
        raise ValueError('Shared dictionary already exists; refusing to overwrite it')
    originals = {p: merge(paths, p) for p, paths in sources.items()}
    document = consolidate(originals)
    archive = ROOT / 'shared/build/archive' / ('dictionaries-before-suite-' + datetime.now().strftime('%Y%m%d-%H%M%S'))
    hashes = {}
    for product, paths in sources.items():
        for path in paths:
            expected = (ROOT / product / 'source/dictionaries').resolve()
            if path.is_symlink() or path.resolve().parent != expected:
                raise ValueError('Unsafe dictionary source')
            backup = archive / product / path.name
            backup.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, backup)
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            if hashlib.sha256(backup.read_bytes()).hexdigest() != digest:
                raise ValueError('Backup hash mismatch')
            hashes[path] = digest
    for path, digest in hashes.items():
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError('Dictionary changed during migration')
    target.parent.mkdir(parents=True, exist_ok=True)
    temporary = target.with_suffix('.json.tmp')
    temporary.write_text(json.dumps(document, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    if json.loads(temporary.read_text(encoding='utf-8'), object_pairs_hook=unique) != document:
        raise ValueError('Merged file verification failed')
    temporary.replace(target)
    report = {'backup': str(archive), 'translations': len(document['translations']),
              'templates': len(document['templates']), 'products': {}}
    for product in PRODUCTS:
        report['products'][product] = {'previous_translations': len(originals[product]['translations']),
            'translation_overrides': len(document['products'][product].get('translations', {})), 'missing': 0, 'changed': 0}
    (archive / 'merge-report.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    for path, digest in hashes.items():
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError('Source changed; retained remaining source files')
        path.unlink()
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
