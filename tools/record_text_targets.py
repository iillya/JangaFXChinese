"""Record static JUI text function candidates for each exact installed product.

This inventory does not approve their ABI or install a Hook.
"""
import hashlib
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NAMES = ('font_init', 'find_or_create_glyph_from_index', 'convert_to_temp_glyphs')


def main():
    products = json.loads((ROOT / 'products.json').read_text(encoding='utf-8'))
    for name, spec in products.items():
        if spec['status'] == 'released':
            continue
        folder = ROOT / name / 'build/analysis'
        host = json.loads((folder / 'host.json').read_text(encoding='utf-8'))
        source = Path(spec['host'])
        data = source.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if digest != spec['sha256'] or digest != host['sha256']:
            raise ValueError(f'{name}: installed binary changed; generate a new host inventory first')
        hits = json.loads((folder / 'text-functions.json').read_text(encoding='utf-8'))
        targets = {}
        for function in NAMES:
            locations = {(int(hit['start'], 16), int(hit['end'], 16))
                         for hit in hits if hit['name'] == function}
            if len(locations) != 1:
                raise ValueError(f'{name}: {function} is not unique: {locations}')
            start, end = locations.pop()
            section = next((part for part in host['sections']
                            if part['rva'] <= start < end <= part['rva'] + part['raw_size']), None)
            if section is None:
                raise ValueError(f'{name}: {function} falls outside a file-backed section')
            offset = section['raw'] + start - section['rva']
            code = data[offset:offset + end - start]
            targets[function] = {'rva': f'0x{start:x}', 'size': len(code),
                                 'sha256': hashlib.sha256(code).hexdigest(),
                                 'first_bytes': code[:16].hex()}
        report = {'product': name, 'host_sha256': digest, 'status': 'static_candidates_only',
                  'warning': 'ABI, font bytes, menu calls, and safe rendering not yet validated.',
                  'functions': targets}
        path = ROOT / name / 'source/compatibility/text_targets.json'
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
        print(name, [(key, value['rva']) for key, value in targets.items()])


if __name__ == '__main__':
    main()
