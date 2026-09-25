"""Reuse exact, previously human-reviewed help text from EmberGen.

Only host-embedded sentences with unchanged placeholders are copied. This
never machine-translates or changes a native node/parameter identifier.
"""
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('GeoGen', 'IlluGen', 'LiquiGen')
PLACEHOLDER = re.compile(r'%(?:\d+\$)?[-+#0 ]*(?:\d+|\*)?(?:\.(?:\d+|\*))?[a-zA-Z]')
CHINESE = re.compile('[\u4e00-\u9fff]')
EXCLUDED = re.compile(r'embergen|https?://|\$|\{|::', re.IGNORECASE)


def translations(path):
    return json.loads(path.read_text(encoding='utf-8'))['translations']


def write(path, name, terms):
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = {'id': name, 'language': 'zh-CN', 'translations': dict(sorted(terms.items()))}
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def main():
    old = {}
    for file in sorted((ROOT / 'EmberGen/source/dictionaries').glob('*_zh.json')):
        old.update(translations(file))
    selected = {}
    for product in PRODUCTS:
        current = {}
        for file in sorted((ROOT / product / 'source/dictionaries').glob('dictionary_*_zh.json')):
            if file.name == 'dictionary_help_zh.json':
                continue
            current.update(translations(file))
        for file in sorted((ROOT / 'shared/dictionaries').glob('dictionary_*_zh.json')):
            if file.name == 'dictionary_help_carryover_zh.json':
                continue
            current.update(translations(file))
        inventory = {item['text'] for item in json.loads(
            (ROOT / product / 'build/analysis/odin-strings.json').read_text(encoding='utf-8'))}
        selected[product] = {source: target for source, target in old.items()
                             if source in inventory and source not in current
                             and len(source) >= 25 and source.count(' ') >= 3
                             and isinstance(target, str) and CHINESE.search(target)
                             and not EXCLUDED.search(source + target)
                             and PLACEHOLDER.findall(source) == PLACEHOLDER.findall(target)}
    common_keys = set.intersection(*(set(terms) for terms in selected.values()))
    common = {key: selected[PRODUCTS[0]][key] for key in common_keys
              if all(selected[name][key] == selected[PRODUCTS[0]][key] for name in PRODUCTS)}
    write(ROOT / 'shared/dictionaries/dictionary_help_carryover_zh.json',
          'jangafx-shared-exact-help-carryover', common)
    print('shared help:', len(common))
    for product in PRODUCTS:
        own = {key: value for key, value in selected[product].items() if key not in common}
        write(ROOT / product / 'source/dictionaries/dictionary_help_zh.json',
              product.lower() + '-exact-help-carryover', own)
        print(product, 'unique help:', len(own))


if __name__ == '__main__':
    main()
