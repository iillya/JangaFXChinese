"""Read-only PE import and UI-string inventory for the installed host."""
import hashlib
import json
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HOST = Path(r'C:\Program Files\JangaFX\EmberGen\EmberGen.exe')

def inspect(output_directory=None, host_path=HOST):
    host_path = Path(host_path).resolve()
    data = host_path.read_bytes()
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    machine, sections = struct.unpack_from('<HH', data, pe + 4)
    optional_size = struct.unpack_from('<H', data, pe + 20)[0]
    optional = pe + 24
    magic = struct.unpack_from('<H', data, optional)[0]
    if magic != 0x20b:
        raise ValueError('Expected PE32+')
    image_base = struct.unpack_from('<Q', data, optional + 24)[0]
    table = optional + optional_size
    mappings = []
    for i in range(sections):
        offset = table + i * 40
        name = data[offset:offset + 8].rstrip(b'\0').decode('ascii')
        size, rva, raw_size, raw = struct.unpack_from('<IIII', data, offset + 8)
        mappings.append(dict(name=name, rva=rva, size=size, raw=raw, raw_size=raw_size))
    def file_offset(rva):
        for s in mappings:
            if s['rva'] <= rva < s['rva'] + s['raw_size']:
                return s['raw'] + rva - s['rva']
        raise ValueError(hex(rva))
    def string(rva):
        offset = file_offset(rva)
        return data[offset:data.index(b'\0', offset)].decode('ascii', errors='replace')
    imports = {}
    import_rva = struct.unpack_from('<I', data, optional + 112 + 8)[0]
    descriptor = file_offset(import_rva)
    while True:
        thunk, _, _, name, iat = struct.unpack_from('<IIIII', data, descriptor)
        if not name: break
        entries = []
        offset = file_offset(thunk or iat)
        while True:
            value = struct.unpack_from('<Q', data, offset)[0]
            if not value: break
            entries.append('#' + str(value & 0xffff) if value >> 63 else string(value + 2))
            offset += 8
        imports[string(name)] = entries
        descriptor += 20
    strings = []
    for s in mappings:
        if s['name'] not in ('.rdata', '.data'): continue
        block = data[s['raw']:s['raw'] + s['raw_size']]
        for m in re.finditer(rb'[\x20-\x7e]{4,500}\x00', block):
            text = m.group()[:-1].decode('ascii')
            if re.search('[A-Za-z]{3}', text):
                strings.append(dict(text=text, rva=s['rva'] + m.start()))
    result = dict(host=str(host_path), sha256=hashlib.sha256(data).hexdigest(), machine=hex(machine),
                  image_base=hex(image_base), sections=mappings, imports=imports, strings=strings)
    out = Path(output_directory) if output_directory else ROOT / 'build' / 'analysis'
    out.mkdir(parents=True, exist_ok=True)
    if (out / 'host.json').exists():
        previous = json.loads((out / 'host.json').read_text(encoding='utf-8'))
        if previous['sha256'] != result['sha256']:
            raise ValueError('Do not overwrite a different host inventory; use a new output_directory')
    (out / 'host.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(dict(sha256=result['sha256'], machine=result['machine'], imports=imports,
                         strings=len(strings)), indent=2))
    return result

if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, help='Separate inventory directory for this host version')
    parser.add_argument('--host', type=Path, default=HOST, help='Exact installed JangaFX executable')
    args = parser.parse_args()
    inspect(args.output_dir, args.host)
