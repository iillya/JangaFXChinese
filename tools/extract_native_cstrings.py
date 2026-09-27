"""Read referenced UTF-8 C strings from the four installed executables.

Unlike a raw ASCII scan, preserve complete multiline/non-ASCII help and require
a data pointer or RIP-relative LEA reference. This is a candidate inventory, not
a declaration that every referenced string belongs to the UI.
"""

import hashlib
import json
import re
import struct
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEA = re.compile(rb"[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]....", re.S)


def extract(product):
    directory = ROOT / product / "build/analysis"
    if product == "EmberGen":
        directory /= "1.2.12"
    meta = json.loads((directory / "host.json").read_text(encoding="utf-8"))
    data = Path(meta["host"]).read_bytes()
    if hashlib.sha256(data).hexdigest() != meta["sha256"]:
        raise ValueError(f"{product}: host changed since the inventory was made")
    base = int(meta["image_base"], 16)
    sections = meta["sections"]
    literals = [s for s in sections if s["name"] in (".rdata", ".data")]
    descriptors = {entry["rva"]: len(entry["text"].encode("utf-8")) for entry in
                   json.loads((directory / "odin-strings.json").read_text(encoding="utf-8"))}
    references = defaultdict(set)
    for section in (s for s in sections if s['name'] in ('.rdata', '.data', '.odinti')):
        for offset in range(section["raw"], section["raw"] + section["raw_size"] - 7, 8):
            target = struct.unpack_from("<Q", data, offset)[0] - base
            if any(s["rva"] <= target < s["rva"] + s["raw_size"] for s in literals):
                references[target].add(section["rva"] + offset - section["raw"])
    for section in sections:
        if section["name"] != ".text":
            continue
        block = data[section["raw"]:section["raw"] + section["raw_size"]]
        for match in LEA.finditer(block):
            address = section["rva"] + match.start()
            target = address + 7 + struct.unpack_from("<i", block, match.start() + 3)[0]
            if any(s["rva"] <= target < s["rva"] + s["raw_size"] for s in literals):
                references[target].add(address)
    found = {}
    for rva, refs in references.items():
        section = next(s for s in literals if s["rva"] <= rva < s["rva"] + s["raw_size"])
        start = section["raw"] + rva - section["rva"]
        end = data.find(b"\0", start, min(start + 12001, section["raw"] + section["raw_size"]))
        if end < 0 or end - start < 3:
            continue
        # A length-delimited Odin string must not be extended into its neighbour.
        if rva in descriptors and end - start != descriptors[rva]:
            continue
        try:
            text = data[start:end].decode("utf-8")
        except UnicodeDecodeError:
            continue
        if not all(c.isprintable() or c in "\r\n\t" for c in text) or not re.search("[A-Za-z]", text):
            continue
        item = found.setdefault(text, {"text": text, "rvas": [], "references": []})
        item["rvas"].append(rva)
        item["references"].extend(sorted(refs))
    entries = sorted(found.values(), key=lambda x: min(x["rvas"]))
    (directory / "native-cstrings.json").write_text(
        json.dumps(entries, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(product, len(entries), "referenced C-string candidates")
    return entries


if __name__ == "__main__":
    for name in ("EmberGen", "GeoGen", "IlluGen", "LiquiGen"):
        extract(name)
