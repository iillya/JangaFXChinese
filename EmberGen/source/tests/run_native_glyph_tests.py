"""Compare pixels and timings with the real font engine; no GUI input."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import statistics
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = "55a51b1a35381cab7839f7eb649202170b527b1c93c55288776e28b5dc3f9b93"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--size-reuse", action="store_true")
    parser.add_argument("--product", choices=("EmberGen", "GeoGen", "IlluGen", "LiquiGen"), default="EmberGen")
    args = parser.parse_args()
    # This fixture uses exact reviewed test addresses, unlike production's
    # relocation-aware resolver. Refuse every other host before DLL injection.
    host = Path(r"C:\Program Files\JangaFX") / args.product / (args.product + ".exe")
    product_root = ROOT.parent / args.product
    expected = EXPECTED if args.product == "EmberGen" else json.loads((ROOT.parent / "products.json").read_text(encoding="utf-8"))[args.product]["sha256"]
    if hashlib.sha256(host.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Native glyph benchmark requires the reviewed {args.product} host")
    out = product_root / ("build/benchmark/pixel-size-reuse" if args.size_reuse else "build/benchmark/glyph-reuse")
    out.mkdir(parents=True, exist_ok=True)
    points = set()
    dictionaries = list((product_root / "source/dictionaries").glob("*_zh.json"))
    if args.product != "EmberGen":
        dictionaries += list((ROOT.parent / "shared/dictionaries").glob("*_zh.json"))
    for path in dictionaries:
        doc = json.loads(path.read_text(encoding="utf-8-sig"))
        for value in doc.get("translations", {}).values():
            points.update(ord(c) for c in value if ord(c) > 31)
    (out / "codepoints.bin").write_bytes(b"".join(struct.pack("<I", value) for value in sorted(points)))
    vcvars = r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    commands = ["@echo off", f'call "{vcvars}" >nul', "if errorlevel 1 exit /b 1", "if not errorlevel 0 exit /b 1"]
    for name, suffix in (("worker", "dll"), ("driver", "exe")):
        source = ROOT / f"source/tests/test_native_glyph_{name}.cpp"
        commands += [f'cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 '
                     f'{"/DTEST_SIZE_REUSE " if args.size_reuse else ""}'
                     f'{"/DTEST_JUI_GLYPHS " if args.product != "EmberGen" else ""}'
                     f'{"/LD " if suffix == "dll" else ""}"{source}" /Fo"{out / (name + ".obj")}" '
                     f'/Fe:"{out / (name + "." + suffix)}"', "if errorlevel 1 exit /b 1", "if not errorlevel 0 exit /b 1"]
    batch = out / "build.bat"
    batch.write_text("\n".join(commands) + "\n", encoding="utf-8")
    subprocess.run([os.environ.get("COMSPEC", "cmd.exe"), "/c", str(batch)], check=True)
    runs = []
    for _ in range(3):
        result_path = out / "native-glyph-result.json"
        result_path.unlink(missing_ok=True)
        subprocess.run([str(out / "driver.exe"), str(host), str(out / "worker.dll")], check=True)
        result = json.loads(result_path.read_text(encoding="utf-8"))
        if (not result["passed"] or result["mismatches"] or result["missing"] or
                result["reused"] != result["checked"] * (2 if args.size_reuse else 1)):
            raise ValueError(f"Native glyph mismatch: {result}")
        runs.append(result)
    original = statistics.median(r["original_ms"] for r in runs)
    optimized = statistics.median(r["reuse_ms"] for r in runs)
    summary = dict(product=args.product, host_sha256=expected, unique_codepoints=len(points), sizes=14, weights=2,
                   comparison_order="alternating", runs=runs, original_median_ms=original,
                   mode="nominal pixel size reuse" if args.size_reuse else "adjacent outline reuse",
                   reuse_median_ms=optimized, component_reduction_percent=100 * (1 - optimized / original),
                   limitations="Headless native rasterization test; excludes atlas/GPU/simulation/frame times.")
    if args.size_reuse:
        a = statistics.median(r["dictionary_original_ms"] for r in runs)
        b = statistics.median(r["dictionary_reuse_ms"] for r in runs)
        summary.update(dictionary_original_median_ms=a, dictionary_reuse_median_ms=b,
                       dictionary_component_reduction_percent=100*(1-b/a),
                       coverage="All dictionary codepoints at 14 sizes; every font glyph at 10, 18 and 32px on two independent faces.",
                       baseline="Outline reuse enabled in both halves; one native pixel size reset before each glyph.")
    (out / "comparison.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
