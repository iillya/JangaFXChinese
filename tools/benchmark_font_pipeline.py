"""Run native font/glyph pipeline comparisons in disposable GUI children.

No input injection. Requires normal user desktop/GPU access, as does the host.
Results are CPU wall times, not presented frame times or FPS.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import struct
from formal_dictionary import load_dictionary

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("product", choices=("EmberGen", "GeoGen", "IlluGen", "LiquiGen"))
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--skip-build", action="store_true")
    parser.add_argument("--small-pages", action="store_true")
    parser.add_argument("--stress", action="store_true")
    args = parser.parse_args()
    host = Path(r"C:\Program Files\JangaFX") / args.product / (args.product + ".exe")
    expected = json.loads((ROOT / "products.json").read_text(encoding="utf-8"))[args.product]["sha256"]
    if hashlib.sha256(host.read_bytes()).hexdigest() != expected:
        raise ValueError("Host changed: benchmark requires its reviewed full profiles")
    out = ROOT / "shared/build/benchmark/font-pipeline" / args.product
    out.mkdir(parents=True, exist_ok=True)
    points_file = out / "stress-points.bin"
    if args.stress:
        document = load_dictionary(args.product)
        points = {ord(cp) for value in document['translations'].values() for cp in value if ord(cp) >= 32}
        points_file.write_bytes(b''.join(struct.pack('<I', point) for point in sorted(points)))
    else:
        points_file.unlink(missing_ok=True)
    if not args.skip_build:
        vcvars = r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
        commands = ["@echo off", f'call "{vcvars}" >nul', "if errorlevel 1 exit /b 1"]
        for source, suffix in (("pipeline", "dll"), ("driver", "exe")):
            defines = ""
            if args.product != "EmberGen":
                profiles = json.loads((ROOT / "shared/build/benchmark/font-pipeline/draw-profiles.json").read_text())
                defines = f"/DTEST_JUI_PIPELINE /DTEST_DRAW_RVA={profiles[args.product]} "
            commands += [f'cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 {defines}'
                         f'{"/LD " if suffix == "dll" else ""}"{ROOT / ("tools/benchmark_font_" + source + ".cpp")}" '
                         f'/Fo"{out / (source + ".obj")}" /Fe:"{out / (source + "." + suffix)}" '
                         f'/link "{ROOT / "shared/build/obj/detours.lib"}" psapi.lib', "if errorlevel 1 exit /b 1"]
        batch = out / "build.bat"
        batch.write_text("\n".join(commands) + "\n", encoding="utf-8")
        subprocess.run([os.environ.get("COMSPEC", "cmd.exe"), "/c", str(batch)], check=True)
    if args.build_only:
        return
    result = out / "pipeline.csv"
    result.unlink(missing_ok=True)
    environment = os.environ.copy()
    environment['JANGAFX_TEST_SMALL_PAGES'] = '1' if args.small_pages else '0'
    subprocess.run([str(out / "driver.exe"), str(host), str(out / "pipeline.dll")], check=True, env=environment)
    rows = list(csv.DictReader(result.open(encoding="utf-8")))
    summary = {"product": args.product, "host_sha256": expected,
               "limitations": "Native font/glyph CPU pipeline; excludes subsequent atlas GPU upload, simulation, frames and FPS.", "modes": {}}
    for mode, label in enumerate(("official_ASCII", "current_Chinese_font_ASCII", "current_Chinese_font_CJK")):
        selected = [r for r in rows if int(r["mode"]) == mode]
        init = [r for r in selected if r["pass"] == "init"]
        cold = [r for r in selected if r["pass"] == "0"]
        warm = [r for r in selected if r["pass"] == "1"]
        if len(init) != 20 or len(cold) != 20 or len(warm) != 20:
            raise ValueError(f"Incomplete pipeline run: {label}")
        summary["modes"][label] = {"font_ms": sum(float(r["font_ms"]) for r in init),
            "cold_glyph_ms": sum(float(r["glyph_ms"]) for r in cold), "warm_glyph_ms": sum(float(r["glyph_ms"]) for r in warm),
            "cold_load_ms": sum(float(r["load_ms"]) for r in cold), "cold_size_ms": sum(float(r["size_ms"]) for r in cold),
            "cold_size_hits": sum(int(r["size_hits"]) for r in cold),
            "cold_max_font_size_ms": max(float(r["glyph_ms"]) for r in cold)}
    (out / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
