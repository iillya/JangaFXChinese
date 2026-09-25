"""Reuse manually reviewed help in another host only for exact source text."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('GeoGen', 'IlluGen', 'LiquiGen')


def terms(path):
    return json.loads(path.read_text(encoding='utf-8'))['translations']


def main():
    reviewed = {product: terms(ROOT / product /
               'source/dictionaries/dictionary_help_manual_zh.json')
                for product in PRODUCTS}
    for product in PRODUCTS:
        folder = ROOT / product / 'source/dictionaries'
        current = {}
        for path in list(folder.glob('dictionary_*_zh.json')) + list(
                (ROOT / 'shared/dictionaries').glob('dictionary_*_zh.json')):
            if path.name == 'dictionary_cross_reused_zh.json':
                continue
            current.update(terms(path))
        inventory = {item['text'] for item in json.loads(
            (ROOT / product / 'build/analysis/odin-strings.json').read_text(encoding='utf-8'))}
        candidates = {}
        conflicts = set()
        for other in PRODUCTS:
            if other == product:
                continue
            for source, target in reviewed[other].items():
                if source not in inventory or source in current:
                    continue
                if source in candidates and candidates[source] != target:
                    conflicts.add(source)
                else:
                    candidates[source] = target
        for source in conflicts:
            candidates.pop(source, None)
        output = folder / 'dictionary_cross_reused_zh.json'
        payload = {'id': product.lower() + '-exact-cross-product-help',
                   'language': 'zh-CN', 'translations': dict(sorted(candidates.items()))}
        output.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        print(product, 'exact manual help reused:', len(candidates), 'conflicts:', len(conflicts))


if __name__ == '__main__':
    main()
