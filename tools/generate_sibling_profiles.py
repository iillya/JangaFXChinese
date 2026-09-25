"""Generate exact, relocation-aware text signatures for the three newer JUI hosts."""
import hashlib
import json
from pathlib import Path

from capstone import Cs, CS_ARCH_X86, CS_MODE_64, CS_GRP_CALL, CS_GRP_JUMP
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_REG_RIP

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('GeoGen', 'IlluGen', 'LiquiGen')


def main():
    result = ['// Generated from hash-verified installed hosts; do not hand-edit.', '#pragma once',
              '#include <cstddef>', '#include <cstdint>', 'namespace JangaFXProfile {',
              'struct TextProfile { const wchar_t* product; size_t size; uint64_t prefix; '
              'uint64_t fingerprint; const unsigned* masked; size_t maskCount; };']
    entries = []
    for name in PRODUCTS:
        base = ROOT / name
        metadata = json.loads((base / 'build/analysis/host.json').read_text(encoding='utf-8'))
        target = json.loads((base / 'source/compatibility/text_targets.json').read_text(encoding='utf-8'))
        data = Path(metadata['host']).read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if digest != metadata['sha256'] or digest != target['host_sha256']:
            raise ValueError(f'{name}: host hash mismatch')
        entry = target['functions']['convert_to_temp_glyphs']
        start = int(entry['rva'], 16)
        section = next(s for s in metadata['sections'] if s['rva'] <= start <
                       start + entry['size'] <= s['rva'] + s['raw_size'])
        file_offset = section['raw'] + start - section['rva']
        code = data[file_offset:file_offset + entry['size']]
        if hashlib.sha256(code).hexdigest() != entry['sha256']:
            raise ValueError(f'{name}: text function changed')
        md = Cs(CS_ARCH_X86, CS_MODE_64)
        md.detail = True
        image_base = int(metadata['image_base'], 16)
        instructions = list(md.disasm(code, image_base + start))
        if sum(ins.size for ins in instructions) != len(code):
            raise ValueError(f'{name}: undecodable text function')
        masked = set()
        for ins in instructions:
            offset = ins.address - image_base - start
            if any(op.type == X86_OP_MEM and op.mem.base == X86_REG_RIP for op in ins.operands):
                masked.update(range(offset + ins.disp_offset, offset + ins.disp_offset + ins.disp_size))
            if ((ins.group(CS_GRP_CALL) or ins.group(CS_GRP_JUMP)) and ins.operands and
                ins.operands[0].type == X86_OP_IMM and not
                    start <= ins.operands[0].imm - image_base < start + len(code)):
                masked.update(range(offset + ins.imm_offset, offset + ins.imm_offset + ins.imm_size))
        if any(i < 8 for i in masked):
            raise ValueError('Profile prefix would be masked')
        fingerprint = 14695981039346656037
        for index, byte in enumerate(code):
            fingerprint = ((fingerprint ^ (0 if index in masked else byte)) *
                           1099511628211) & ((1 << 64) - 1)
        mask_list = sorted(masked)
        result.append(f'inline constexpr unsigned mask_{name}[] = {{' +
                      ','.join(map(str, mask_list)) + '};')
        entries.append(f'{{L"{name}",{len(code)},0x{int.from_bytes(code[:8], "little"):016x}ULL,'
                       f'0x{fingerprint:016x}ULL,mask_{name},{len(mask_list)}}}')
        print(name, 'convert size', len(code), 'relocation bytes', len(mask_list),
              'fingerprint', f'{fingerprint:016x}')
    result.append('inline constexpr TextProfile profiles[] = {' + ','.join(entries) + '};')
    result.append('}')
    output = ROOT / 'shared/runtime/generated_text_profiles.h'
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text('\n'.join(result) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
