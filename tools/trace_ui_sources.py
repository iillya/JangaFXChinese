"""Read-only candidate provenance using PE unwind ranges and Odin locations.

A matching RIP-relative LEA is a reference candidate, not proof of a render
call. Output is for human review; this tool never promotes translations.
"""
import bisect
import hashlib
import json
from pathlib import Path
import re
import struct

from audit_ui_coverage import ROOT, PRODUCTS, analysis, dictionaries, write

LEA = re.compile(rb'[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]....', re.S)


def trace(product):
    folder = analysis(product)
    meta = json.loads((folder / 'host.json').read_text(encoding='utf-8'))
    data = Path(meta['host']).read_bytes()
    if hashlib.sha256(data).hexdigest() != meta['sha256']:
        raise ValueError(f'{product}: executable changed')
    base = int(meta['image_base'], 16)
    sections = meta['sections']
    native = json.loads((folder / 'odin-strings.json').read_text(encoding='utf-8'))
    cstrings = json.loads((folder / 'native-cstrings.json').read_text(encoding='utf-8'))
    by_address = {base + item['rva']: item['text'] for item in native}
    targets = {}
    for item in cstrings:
        for rva in item['rvas']:
            targets.setdefault(rva, set()).add(item['text'])
    for item in native:
        targets.setdefault(item['rva'], set()).add(item['text'])
        for offset in item['references']:
            section = next(s for s in sections if s['raw'] <= offset < s['raw'] + s['raw_size'])
            targets.setdefault(section['rva'] + offset - section['raw'], set()).add(item['text'])
    locations = {}
    for section in sections:
        if section['name'] not in ('.rdata', '.data'):
            continue
        for offset in range(section['raw'], section['raw'] + section['raw_size'] - 39, 8):
            file_ptr, file_size, line, column, proc_ptr, proc_size = struct.unpack_from('<QQIIQQ', data, offset)
            filename, procedure = by_address.get(file_ptr), by_address.get(proc_ptr)
            if not filename or not filename.endswith('.odin') or not procedure:
                continue
            if len(filename.encode('utf-8')) != file_size or len(procedure.encode('utf-8')) != proc_size:
                continue
            if not 0 < line < 100000 or not 0 < column < 10000:
                continue
            rva = section['rva'] + offset - section['raw']
            locations[rva] = {'file': filename, 'procedure': procedure, 'line': line}
    pdata = next(s for s in sections if s['name'] == '.pdata')
    functions = sorted((start, end) for start, end, _ in (
        struct.unpack_from('<III', data, offset)
        for offset in range(pdata['raw'], pdata['raw'] + pdata['raw_size'] - 11, 12)) if 0 < start < end)
    starts = [start for start, _ in functions]
    groups = {}
    text_section = next(s for s in sections if s['name'] == '.text')
    block = data[text_section['raw']:text_section['raw'] + text_section['raw_size']]
    for match in LEA.finditer(block):
        rva = text_section['rva'] + match.start()
        target = rva + 7 + struct.unpack_from('<i', block, match.start() + 3)[0]
        if target not in targets and target not in locations:
            continue
        index = bisect.bisect_right(starts, rva) - 1
        if index < 0 or rva >= functions[index][1]:
            continue
        start, end = functions[index]
        entry = groups.setdefault(start, {'start': start, 'end': end, 'locations': [], 'strings': {}})
        if target in locations and locations[target] not in entry['locations']:
            entry['locations'].append(locations[target])
        for string in targets.get(target, ()):
            entry['strings'].setdefault(string, []).append(rva)
    translated = dictionaries(product)
    candidates = []
    for group in groups.values():
        ui_locations = [loc for loc in group['locations'] if
                        re.search(r'/(?:jui|ui)/|/ui[^/]*\.odin$', loc['file'])]
        if not ui_locations:
            continue
        for string, references in group['strings'].items():
            if string in translated or not re.search('[A-Za-z]', string):
                continue
            if string.startswith('#') or '.odin' in string or not 2 <= len(string) <= 4000:
                continue
            candidates.append({'text': string, 'function': [group['start'], group['end']],
                               'references': references, 'locations': ui_locations})
    output = ROOT / 'shared/build/coverage-audit' / product / 'callsite-candidates.json'
    write(output, candidates)
    print(product, len(locations), 'source records;', len(candidates), 'UI-function candidates')
    return candidates


if __name__ == '__main__':
    for product in PRODUCTS:
        trace(product)
