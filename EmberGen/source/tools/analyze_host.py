"""Locate or disassemble host functions using a hash-matched, read-only inventory."""
import argparse
import bisect
import hashlib
import json
import struct
from pathlib import Path

from capstone import Cs, CS_ARCH_X86, CS_MODE_64

ROOT = Path(__file__).resolve().parents[2]
NEEDLES = {
    'text': {'convert_to_temp_glyphs', 'find_or_create_glyph_from_index',
             'font_init', 'accumulate_glyphs_to_font'},
    'menu': {'menu_bar_item', '#menu_bar', 'Help', 'Account', 'Settings',
             'C:/Users/Capta/dev/jangafx/repo_old/embergen2/ui_menubar.odin'},
}


class Host:
    def __init__(self, directory):
        self.meta = json.loads((directory / 'host.json').read_text(encoding='utf-8'))
        self.data = Path(self.meta['host']).read_bytes()
        if hashlib.sha256(self.data).hexdigest() != self.meta['sha256']:
            raise ValueError('Host changed; select its matching --inventory-dir. Old offsets are unsafe.')
        self.base = int(self.meta['image_base'], 16)
        self.sections = self.meta['sections']
        pdata = self.section('.pdata')
        self.functions = sorted(
            (start, end) for start, end, _ in
            (struct.unpack_from('<III', self.data, offset) for offset in
             range(pdata['raw'], pdata['raw'] + pdata['raw_size'] - 11, 12))
            if start and end > start)
        self.starts = [start for start, _ in self.functions]
        self.disassembler = Cs(CS_ARCH_X86, CS_MODE_64)

    def section(self, name):
        return next(section for section in self.sections if section['name'] == name)

    def containing(self, rva):
        index = bisect.bisect_right(self.starts, rva) - 1
        if index < 0 or rva >= self.functions[index][1]:
            return None
        return self.functions[index]

    def disassemble(self, start, end):
        for section in self.sections:
            if section['rva'] <= start < end <= section['rva'] + section['raw_size']:
                raw = section['raw'] + start - section['rva']
                code = self.data[raw:raw + end - start]
                return [f'{ins.address - self.base:08x} {ins.mnemonic} {ins.op_str}'
                        for ins in self.disassembler.disasm(code, self.base + start)]
        raise ValueError(f'Function outside file-backed sections: {start:x}-{end:x}')

    def locate(self, kind):
        targets = {self.base + entry['rva']: entry['text'] for entry in self.meta['strings']
                   if entry['text'] in NEEDLES[kind]}
        # Odin source-location records contain a procedure name pointer/length.
        for section in self.sections:
            if section['name'] not in ('.rdata', '.data'):
                continue
            for offset in range(section['raw'], section['raw'] + section['raw_size'] - 7, 8):
                value = struct.unpack_from('<Q', self.data, offset)[0]
                if value in targets:
                    name = targets[value]
                    record = self.base + section['rva'] + offset - section['raw']
                    for delta in (0, -16, -24, -32):
                        targets[record + delta] = name
        text = self.section('.text')
        code = self.data[text['raw']:text['raw'] + text['raw_size']]
        hits = []
        for offset in range(len(code) - 6):
            if code[offset] not in (0x48, 0x4c) or code[offset + 1] != 0x8d or code[offset + 2] & 0xc7 != 5:
                continue
            rva = text['rva'] + offset
            destination = self.base + rva + 7 + struct.unpack_from('<i', code, offset + 3)[0]
            function = self.containing(rva)
            if destination in targets and function:
                start, end = function
                hits.append(dict(name=targets[destination], reference=hex(rva), start=hex(start), end=hex(end)))
        return hits


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory-dir', type=Path, default=ROOT / 'build/analysis')
    parser.add_argument('action', choices=('text', 'menu', 'disassemble'))
    parser.add_argument('rvas', nargs='*', help='Hex RVAs for disassemble')
    args = parser.parse_args()
    if (args.action == 'disassemble') != bool(args.rvas):
        parser.error('Only disassemble takes one or more hex RVAs')
    host = Host(args.inventory_dir)  # Validate before writing any outputs.
    if args.action == 'disassemble':
        functions = []
        for value in args.rvas:
            function = host.containing(int(value, 16))
            if function is None:
                parser.error(f'No function contains RVA {value}')
            functions.append(function)
        stem = 'function-details'
    else:
        hits = host.locate(args.action)
        stem = args.action + '-functions'
        (args.inventory_dir / (stem + '.json')).write_text(json.dumps(hits, indent=2) + '\n', encoding='utf-8')
        functions = [(int(hit['start'], 16), int(hit['end'], 16)) for hit in hits]
    lines = []
    for start, end in dict.fromkeys(functions):
        lines.append(f'FUNCTION {start:x}-{end:x}')
        lines.extend(host.disassemble(start, end))
    output = args.inventory_dir / (stem + '.asm')
    output.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print(f'{len(set(functions))} functions: {output}')


if __name__ == '__main__':
    main()
