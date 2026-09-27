"""Locate the reviewed complete draw bodies for the disposable atlas fixture."""
import hashlib
import json
from pathlib import Path
import sys
from generate_sibling_wrap_profiles import code_at, mask_for, fingerprint

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "EmberGen/source/tools"))
from analyze_host import Host


def main():
    products = json.loads((ROOT / "products.json").read_text(encoding="utf-8"))
    geo = Host(ROOT / "GeoGen/build/analysis")
    start, end = geo.containing(0x2d5ce0)
    code = code_at(geo.meta, geo.data, start, end - start)
    masks = mask_for(code, start)
    expected = fingerprint(code, masks)
    resolved = {}
    for product in ("GeoGen", "IlluGen", "LiquiGen"):
        host = Host(ROOT / product / "build/analysis")
        if hashlib.sha256(host.data).hexdigest() != products[product]["sha256"]:
            raise ValueError(f"Changed host: {product}")
        section = host.section(".text")
        begin, finish = section["raw"], section["raw"] + section["raw_size"]
        matches = []
        pos = host.data.find(code[:8], begin, finish)
        while pos >= 0:
            if pos + len(code) <= finish and fingerprint(host.data[pos:pos+len(code)], masks) == expected:
                matches.append(section["rva"] + pos - begin)
            pos = host.data.find(code[:8], pos + 1, finish)
        if len(matches) != 1:
            raise ValueError(f"Nonunique draw body: {product} {matches}")
        resolved[product] = matches[0]
    out = ROOT / "shared/build/benchmark/font-pipeline"
    out.mkdir(parents=True, exist_ok=True)
    (out / "draw-profiles.json").write_text(json.dumps(resolved, indent=2) + "\n", encoding="utf-8")
    print(resolved)


if __name__ == "__main__":
    main()
