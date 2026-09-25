"""Publish only existing human translations whose exact source is in this host.

The candidate inputs are generated from EmberGen's reviewed dictionaries. This
script does no translation; it checks current host inventories and placeholders.
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('GeoGen', 'IlluGen', 'LiquiGen')
PLACEHOLDER = re.compile(r'%(?:\d+\$)?[-+#0 ]*(?:\d+|\*)?(?:\.(?:\d+|\*))?[a-zA-Z]')


def document(path):
    return json.loads(path.read_text(encoding='utf-8'))['translations']


def verified(source, translated, inventory):
    return (source in inventory and isinstance(translated, str) and translated.strip()
            and PLACEHOLDER.findall(source) == PLACEHOLDER.findall(translated))


def write(path, name, entries):
    path.parent.mkdir(parents=True, exist_ok=True)
    data = {'id': name, 'language': 'zh-CN', 'translations': dict(sorted(entries.items()))}
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def main():
    inventories = {}
    for product in PRODUCTS:
        path = ROOT / product / 'build/analysis/odin-strings.json'
        inventories[product] = {item['text'] for item in json.loads(path.read_text(encoding='utf-8'))}
    common = document(ROOT / 'shared/dictionaries/common_carryover.candidate.json')
    all_three = set.intersection(*inventories.values())
    common = {key: value for key, value in common.items() if verified(key, value, all_three)}
    write(ROOT / 'shared/dictionaries/dictionary_carryover_zh.json', 'jangafx-common-exact-carryover', common)
    print('Common exact translations:', len(common))
    for product in PRODUCTS:
        own = document(ROOT / product / 'source/dictionaries/carryover.candidate.json')
        own = {key: value for key, value in own.items() if verified(key, value, inventories[product])}
        write(ROOT / product / 'source/dictionaries/dictionary_product_zh.json',
              product.lower() + '-exact-carryover', own)
        print(product, 'exact product translations:', len(own))


if __name__ == '__main__':
    main()
