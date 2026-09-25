"""Assemble human-reviewed translations; never generate translations automatically."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = '895b456e4c9e4bf51bcf555aee195eda10f95cf1a3d59c53f865c6226da834b3'

def main():
    inventory = json.loads((ROOT / 'build/analysis/host.json').read_text(encoding='utf-8'))
    if inventory['sha256'] != EXPECTED:
        raise ValueError('Source inventory does not match the reviewed host build')
    translations = {}
    descriptors = json.loads((ROOT / 'build/analysis/odin-strings.json').read_text(encoding='utf-8'))
    for line in Path(__file__).with_name('reviewed_ui.tsv').read_text(encoding='utf-8').splitlines():
        if not line.strip():
            continue
        index, value = line.split('\t', 1)
        if index.startswith('c'):
            command = descriptors[int(index[1:])]['text']
            if not re.fullmatch(r'[a-z][a-z0-9]*(?:-[a-z0-9]+)*', command):
                raise ValueError(f'Not a command identifier: {index}: {command}')
            key = command.replace('-', ' ').title()
        elif index.startswith('d'):
            key = descriptors[int(index[1:])]['text']
        elif index.startswith('e'):
            key = inventory['strings'][int(index[1:])]['text']
        else:
            key = inventory['strings'][int(index)]['text']
        value = value.replace('\\n', '\n')
        if not value.strip():
            raise ValueError(f'Empty translation: {index}')
        if key in translations and translations[key] != value:
            raise ValueError(f'Conflicting translation: {index}: {key}')
        translations[key] = value
        if index.startswith('c'):
            translations.setdefault(key[:1] + key[1:].lower(), value)
        if index.startswith('e'):
            # Reviewed enum labels may be rendered with underscores converted to spaces.
            alias = key.lstrip('_').replace('_', ' ')
            if alias in translations and translations[alias] != value:
                raise ValueError(f'Conflicting enum alias: {alias}')
            translations[alias] = value
    out = ROOT / 'source/dictionaries/dictionary_nodes_ui_zh.json'
    out.write_text(json.dumps({'id': 'embergen-nodes-ui', 'language': 'zh-CN',
                              'translations': translations}, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f'{out.name}: {len(translations)} reviewed translations')

if __name__ == '__main__':
    main()
