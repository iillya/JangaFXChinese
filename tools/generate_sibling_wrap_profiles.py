"""Verify and fingerprint the common JUI wrap and measure functions.

The IlluGen anchors were identified from call sites to its verified glyph
converter. Matching every installed sibling proves the shared implementation;
runtime still scans for a unique exact code fingerprint before attaching.
"""

import hashlib
import json
from pathlib import Path

from capstone import Cs, CS_ARCH_X86, CS_MODE_64, CS_GRP_CALL, CS_GRP_JUMP
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_REG_RIP


ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ("GeoGen", "IlluGen", "LiquiGen")
ANCHORS = {"wrap": (0x9DC80, 944), "measure": (0x2AF330, 332),
           "layout": (0x9CB50, 1692), "text_widget": (0x99510, 228)}


def code_at(meta, data, rva, size):
    section = next((part for part in meta["sections"] if
                    part["rva"] <= rva < rva + size <= part["rva"] + part["raw_size"]), None)
    if section is None or not (section["name"] == ".text"):
        raise ValueError(f"code outside .text: {rva:x}")
    offset = section["raw"] + rva - section["rva"]
    return data[offset:offset + size]


def mask_for(code, rva):
    disassembler = Cs(CS_ARCH_X86, CS_MODE_64)
    disassembler.detail = True
    instructions = list(disassembler.disasm(code, rva))
    if sum(ins.size for ins in instructions) != len(code):
        raise ValueError(f"undecodable function: {rva:x}")
    masked = set()
    for ins in instructions:
        offset = ins.address - rva
        if any(op.type == X86_OP_MEM and op.mem.base == X86_REG_RIP for op in ins.operands):
            # RIP-relative x64 addressing always encodes disp32. Capstone 5
            # reports the operand width (2) for some SSE word-memory operands.
            masked.update(range(offset + ins.disp_offset, offset + ins.disp_offset + 4))
        if ((ins.group(CS_GRP_CALL) or ins.group(CS_GRP_JUMP)) and ins.operands and
                ins.operands[0].type == X86_OP_IMM and not
                rva <= ins.operands[0].imm < rva + len(code)):
            masked.update(range(offset + ins.imm_offset, offset + ins.imm_offset + ins.imm_size))
    if any(index < 8 for index in masked):
        raise ValueError("masked prefix")
    return sorted(masked)


def fingerprint(code, masked):
    skip = set(masked)
    value = 14695981039346656037
    for index, byte in enumerate(code):
        value = ((value ^ (0 if index in skip else byte)) * 1099511628211) & ((1 << 64) - 1)
    return value


def main():
    products = json.loads((ROOT / "products.json").read_text(encoding="utf-8"))
    hosts = {}
    for name in PRODUCTS:
        meta = json.loads((ROOT / name / "build/analysis/host.json").read_text(encoding="utf-8"))
        data = Path(meta["host"]).read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if digest != meta["sha256"] or digest != products[name]["sha256"]:
            raise ValueError(f"{name}: installed host changed")
        hosts[name] = (meta, data)
    illu_meta, illu_data = hosts["IlluGen"]
    lines = ["// Generated from hash-verified installed JUI hosts; do not hand-edit.",
             "#pragma once", "#include \"generated_text_profiles.h\"", "namespace JangaFXWrapProfile {"]
    for kind, (rva, size) in ANCHORS.items():
        anchor = code_at(illu_meta, illu_data, rva, size)
        masked = mask_for(anchor, rva)
        expected = fingerprint(anchor, masked)
        prefix = anchor[:8]
        lines.append(f"inline constexpr unsigned mask_{kind}[] = {{" + ",".join(map(str, masked)) + "};")
        for name, (meta, data) in hosts.items():
            section = next(part for part in meta["sections"] if part["name"] == ".text")
            begin, end = section["raw"], section["raw"] + section["raw_size"]
            matches = []
            position = data.find(prefix, begin, end)
            while position >= 0 and position + size <= end:
                if fingerprint(data[position:position + size], masked) == expected:
                    matches.append(section["rva"] + position - begin)
                position = data.find(prefix, position + 1, end)
            if len(matches) != 1:
                raise ValueError(f"{name}: {kind} matches {matches}")
            print(name, kind, f"rva=0x{matches[0]:x}")
        lines.append(f"inline constexpr JangaFXProfile::TextProfile {kind} = "
                     f"{{L\"JUI {kind}\",{size},0x{int.from_bytes(prefix, 'little'):016x}ULL,"
                     f"0x{expected:016x}ULL,mask_{kind},{len(masked)}}};")
    lines.append("}")
    (ROOT / "shared/runtime/generated_wrap_profiles.h").write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
