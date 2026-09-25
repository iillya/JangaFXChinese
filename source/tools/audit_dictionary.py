"""Validate delivered dictionaries and save reproducible coverage totals."""
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FORMAT = re.compile(r'(?<![0-9])%(?:[-+ #0]*\d*(?:\.\d+)?)[diuxXofFeEgGsqv](?![A-Za-z])')

def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate JSON key: {key}')
        result[key] = value
    return result

def main():
    merged, counts, duplicates = {}, {}, 0
    for path in sorted((ROOT / 'source/dictionaries').glob('*_zh.json')):
        entries = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique_object)['translations']
        counts[path.name] = len(entries)
        for source, target in entries.items():
            assert isinstance(target, str) and target.strip(), (path.name, source)
            assert FORMAT.findall(source.replace('%%', '')) == FORMAT.findall(target.replace('%%', '')), (source, target)
            assert re.findall(r'\$link=([^\{]+)\{', source) == re.findall(r'\$link=([^\{]+)\{', target), source
            if '##' in source:
                assert source.split('##', 1)[1] == target.split('##', 1)[1], source
            if source in merged:
                assert merged[source] == target, (source, merged[source], target)
                duplicates += 1
            merged[source] = target
    product = json.loads((ROOT / 'source/installer/installer_product.json').read_text(encoding='utf-8'))
    assert set(counts) == {Path(k).name for k in product['payload'] if k.startswith('translations/')}
    inventory = json.loads((ROOT / 'build/analysis/host.json').read_text(encoding='utf-8'))
    descriptors = json.loads((ROOT / 'build/analysis/odin-strings.json').read_text(encoding='utf-8'))
    reviewed = Path(__file__).with_name('reviewed_ui.tsv').read_text(encoding='utf-8').splitlines()
    report = {
        'source_inventory_host_sha256': inventory['sha256'],
        'installed_host_sha256': hashlib.sha256(Path(inventory['host']).read_bytes()).hexdigest(),
        'dictionary_files': counts,
        'unique_translations': len(merged),
        'identical_cross_file_duplicates': duplicates,
        'conflicting_translations': 0,
        'blank_translations': 0,
        'reviewed_source_records': len(reviewed),
        'static_string_candidates_not_ui_count': len(descriptors),
        'scope': 'Reviewed local UI labels, node definitions, parameter help, enum choices, menu and timeline controls. Command-case and enum-space aliases included.',
        'limits': ['Network news content changes independently of the binary.',
                   'User project names, paths and identifiers are intentionally preserved.',
                   'Static dictionary coverage is not proof of every runtime screen being translated.'],
        'sha256': {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (ROOT / 'source/dictionaries').glob('*_zh.json')},
    }
    (ROOT / 'build/analysis/dictionary-audit.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False, indent=2))

if __name__ == '__main__':
    main()
