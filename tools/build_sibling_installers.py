"""Build independent, allowlisted Inno installers for the sibling products."""
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ISCC = ROOT.parent / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'
TEMPLATE = ROOT / 'shared/installer/sibling.iss.in'


def main():
    if not ISCC.is_file():
        raise FileNotFoundError(ISCC)
    products = json.loads((ROOT / 'products.json').read_text(encoding='utf-8'))
    template = TEMPLATE.read_text(encoding='utf-8')
    for product in ('GeoGen', 'IlluGen', 'LiquiGen'):
        specification = products[product]
        source = ROOT / product
        output = source / 'dist'
        output.mkdir(exist_ok=True)
        script = source / 'build/installer/setup.iss'
        script.parent.mkdir(parents=True, exist_ok=True)
        text = (template.replace('@@PRODUCT@@', product)
                .replace('@@EXTENSION@@', specification['project_extension'])
                .replace('@@SOURCE_ROOT@@', str(source))
                .replace('@@OUTPUT_ROOT@@', str(output)))
        script.write_text(text, encoding='utf-8-sig')
        subprocess.run([str(ISCC), str(script)], check=True, cwd=script.parent)
        print(product, 'installer:', output / f'{product}ChineseInstaller.exe')


if __name__ == '__main__':
    main()
