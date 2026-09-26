"""Rebuild the three product inventories from hash-verified local executables."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def run(*args):
    subprocess.run([sys.executable, *map(str, args)], check=True, cwd=ROOT)


def main():
    products = json.loads((ROOT / 'products.json').read_text(encoding='utf-8'))
    tools = ROOT / 'EmberGen/source/tools'
    # Release status is not a reason to skip source extraction. EmberGen uses
    # its separate versioned inventory; this tool owns the three JUI siblings.
    for name in ('GeoGen', 'IlluGen', 'LiquiGen'):
        spec = products[name]
        host = Path(spec['host'])
        if hashlib.sha256(host.read_bytes()).hexdigest() != spec['sha256']:
            raise ValueError(f'{name}: installed executable differs from the reviewed build')
        output = ROOT / name / 'build/analysis'
        run(tools / 'inspect_host.py', '--host', host, '--output-dir', output)
        run(tools / 'extract_ui_inventory.py', '--inventory-dir', output)
        run(tools / 'analyze_host.py', '--inventory-dir', output, 'text')
    run(ROOT / 'tools/record_text_targets.py')
    run(ROOT / 'tools/seed_shared_translations.py')


if __name__ == '__main__':
    main()
