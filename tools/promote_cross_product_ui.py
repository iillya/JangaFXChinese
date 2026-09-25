"""Reuse reviewed UI labels across products when the native text matches exactly."""

import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('GeoGen', 'IlluGen', 'LiquiGen')
OUTPUT = 'dictionary_cross_ui_zh.json'


def translations(path):
    return json.loads(path.read_text(encoding='utf-8'))['translations']


def main():
    reviewed = {
        product: translations(
            ROOT / product / 'source/dictionaries/dictionary_ui_zh.json')
        for product in PRODUCTS
    }
    for product in PRODUCTS:
        folder = ROOT / product / 'source/dictionaries'
        existing = {}
        for path in list(folder.glob('dictionary_*_zh.json')) + list(
                (ROOT / 'shared/dictionaries').glob('dictionary_*_zh.json')):
            if path.name != OUTPUT:
                existing.update(translations(path))
        native = {
            item['text'] for item in json.loads(
                (ROOT / product / 'build/analysis/odin-strings.json').read_text(
                    encoding='utf-8'))
        }
        reused = {}
        conflicts = set()
        for other in PRODUCTS:
            if other == product:
                continue
            for source, target in reviewed[other].items():
                if source not in native or source in existing:
                    continue
                if source in reused and reused[source] != target:
                    conflicts.add(source)
                else:
                    reused[source] = target
        for source in conflicts:
            reused.pop(source, None)
        payload = {
            'id': product.lower() + '-exact-cross-product-ui',
            'language': 'zh-CN',
            'translations': dict(sorted(reused.items())),
        }
        (folder / OUTPUT).write_text(
            json.dumps(payload, ensure_ascii=False, indent=2) + '\n',
            encoding='utf-8')
        print(product, 'exact UI reused:', len(reused),
              'conflicts:', len(conflicts))


if __name__ == '__main__':
    main()
