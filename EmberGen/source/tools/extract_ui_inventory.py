"""Read static Odin string descriptors, preserving short labels and multiline help."""
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def extract(host):
    data = Path(host['host']).read_bytes()
    import hashlib
    if hashlib.sha256(data).hexdigest() != host['sha256']:
        raise ValueError('Host changed since inventory extraction; use a matching inventory')
    base = int(host['image_base'], 16)
    sections = host['sections']
    found = {}
    for section in sections:
        if section['name'] not in ('.rdata', '.data', '.odinti'):
            continue
        for off in range(section['raw'], section['raw'] + section['raw_size'] - 15, 8):
            ptr, length = struct.unpack_from('<QQ', data, off)
            if not 1 <= length <= 12000:
                continue
            rva = ptr - base
            target = next((s for s in sections if s['name'] in ('.rdata', '.data', '.odinti') and s['rva'] <= rva and rva + length <= s['rva'] + s['raw_size']), None)
            if target is None:
                continue
            start = target['raw'] + rva - target['rva']
            try:
                value = data[start:start + length].decode('utf-8')
            except UnicodeDecodeError:
                continue
            if not any(c.isalpha() for c in value) or any(ord(c) < 32 and c not in '\n\r\t' for c in value):
                continue
            found.setdefault(value, {'text': value, 'rva': rva, 'references': []})['references'].append(off)
    result = sorted(found.values(), key=lambda x: x['rva'])
    return result


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory-dir', type=Path, default=ROOT / 'build/analysis',
                        help='Directory containing host.json for this exact executable')
    inventory_dir = parser.parse_args().inventory_dir
    host = json.loads((inventory_dir / 'host.json').read_text(encoding='utf-8'))
    result = extract(host)
    out = inventory_dir / 'odin-strings.json'
    out.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(f'{len(result)} distinct static string descriptors (raw candidates, not a UI count)')

if __name__ == '__main__':
    main()
