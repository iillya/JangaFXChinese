"""Reuse reviewed, identical UI labels; never synthesize new translations."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('GeoGen', 'IlluGen', 'LiquiGen')


def usable(source, target):
    if not isinstance(source, str) or not isinstance(target, str):
        return False
    if not 1 <= len(source) <= 120 or not target.strip():
        return False
    if '\n' in source or '\r' in source or '\t' in source:
        return False
    if re.search(r'embergen|https?://|[\\/]|::|\$|\{', source, re.I):
        return False
    if re.search(r'embergen|https?://', target, re.I):
        return False
    if source.endswith(('.', '!', '?')) and len(source.split()) > 5:
        return False
    return True


def main():
    originals = {}
    for path in sorted((ROOT / 'EmberGen/source/dictionaries').glob('*_zh.json')):
        document = json.loads(path.read_text(encoding='utf-8'))
        for source, target in document['translations'].items():
            if usable(source, target):
                originals[source] = target
    inventories = {}
    for product in PRODUCTS:
        path = ROOT / product / 'build/analysis/odin-strings.json'
        inventories[product] = {entry['text'] for entry in json.loads(path.read_text(encoding='utf-8'))}
    common = set.intersection(*inventories.values()) & originals.keys()
    shared = {source: originals[source] for source in sorted(common)}
    output = ROOT / 'shared/dictionaries/common_carryover.candidate.json'
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps({'id': 'jangafx-common-carryover', 'language': 'zh-CN',
                                  'translations': shared}, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print('Shared across all three installed hosts:', len(shared))
    for product in PRODUCTS:
        own = sorted((inventories[product] & originals.keys()) - common)
        document = {'id': product.lower() + '-carryover-candidate', 'language': 'zh-CN',
                    'translations': {source: originals[source] for source in own}}
        target = ROOT / product / 'source/dictionaries/carryover.candidate.json'
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(document, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        print(product, 'additional exact-source carryover:', len(own))


if __name__ == '__main__':
    main()
