"""Recover reflected name arrays, preserving groups for human UI review.

These include library enums: an array is not by itself evidence of visible UI.
No dictionary entries are automatically promoted.
"""
import hashlib
import re
import struct
from pathlib import Path
from audit_ui_coverage import PRODUCTS, ROOT, analysis, read, write


def extract(product):
    host = read(analysis(product) / 'host.json')
    data = Path(host['host']).read_bytes()
    if hashlib.sha256(data).hexdigest() != host['sha256']:
        raise ValueError('Host inventory changed: ' + product)
    base = int(host['image_base'], 16)
    strings = {base + s['rva']: s['text'] for s in host['strings']}
    groups = []
    for section in host['sections']:
        if section['name'] not in ('.rdata', '.data', '.odinti'):
            continue
        offset, end = section['raw'], section['raw'] + section['raw_size']
        while offset + 16 <= end:
            start, names = offset, []
            while offset + 16 <= end:
                ptr, length = struct.unpack_from('<QQ', data, offset)
                name = strings.get(ptr, '')
                if not name or len(name.encode()) != length or not re.fullmatch(r'[A-Za-z][A-Za-z0-9_]*', name):
                    break
                names.append(name)
                offset += 16
            if len(names) >= 2:
                groups.append({'rva': section['rva'] + start - section['raw'], 'names': names})
            offset = max(offset, start + 8)
    write(ROOT / 'shared/build/coverage-audit' / product / 'reflected-name-arrays.json', groups)
    return groups


if __name__ == '__main__':
    for product in PRODUCTS:
        groups = extract(product)
        print(product, len(groups), 'name arrays (unreviewed)')
