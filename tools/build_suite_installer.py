"""Bundle verified release installers behind a single product-selection wizard."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

from audit_release_dictionaries import audit, unique_object

ROOT = Path(__file__).resolve().parents[1]
VERSION = (ROOT / 'RELEASE_VERSION').read_text(encoding='ascii').strip()
PRODUCTS = ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen')
ISCC = ROOT.parent / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'
SUPPORT = ROOT / 'shared/build/out/support.dll'
INSTALLER_NAME = f'JangaFXChinese-v{VERSION}-Setup.exe'


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def iss_string(value):
    value = str(value)
    if any(character in value for character in '\r\n\0"{}'):
        raise ValueError('Unsupported Inno source path')
    return value


def pascal_string(value):
    return "'" + str(value).replace("'", "''") + "'"


def verified_packages():
    packages = []
    for product in PRODUCTS:
        audit(product)
        release = ROOT / product / 'dist'
        manifest = json.loads((release / 'release-manifest.json').read_text(encoding='utf-8'),
                              object_pairs_hook=unique_object)
        expected = f'{product}Chinese-v{VERSION}-Setup.exe'
        if manifest['installer'] != expected or manifest.get('test_mode', False):
            raise ValueError(f'{product}: expected a production v{VERSION} installer')
        installer = release / expected
        if installer.is_symlink() or digest(installer) != manifest['sha256']:
            raise ValueError(f'{product}: installer hash differs')
        # Also reject a rebuilt/stale native payload underneath a valid old package.
        for entry in manifest['payload']:
            name = entry['name'].replace('\\', '/')
            parts = Path(name).parts
            if Path(name).is_absolute() or '..' in parts:
                raise ValueError('Unsafe child payload path')
            staged = ROOT / product / 'build/out' / name
            if name == '.inno/support.dll':
                staged = ROOT / product / 'build/out/support.dll'
            if digest(staged) != entry['sha256']:
                raise ValueError(f'{product}: staged runtime differs from packaged runtime')
            if entry.get('size') != staged.stat().st_size:
                raise ValueError(f'{product}: missing or stale payload size')
        packages.append({'product': product, 'path': installer, 'manifest': manifest})
    return packages


def compile_suite(packages, output, test_mode=False):
    if tuple(package['product'] for package in packages) != PRODUCTS:
        raise ValueError('Expected exactly four ordered products')
    if not ISCC.is_file() or not SUPPORT.is_file():
        raise FileNotFoundError('Build Inno Setup support and all four packages first')
    if any(name.encode() + b'\0' not in SUPPORT.read_bytes() for name in (
            'CheckProductTarget', 'CheckProductTargetEx', 'StopProductProcesses', 'QueryProductProcesses',
            'CreateInstallProgress', 'CloseInstallProgress', 'ReportInstallProgress')):
        raise ValueError('Native installer validation export missing')
    build = ROOT / 'shared/build/installer'
    build.mkdir(parents=True, exist_ok=True)
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    files = [f'Source: "{iss_string(SUPPORT)}"; DestName: "suite-support.dll"; Flags: dontcopy']
    # Inno 7's uncompressed uninstall program is much larger than the compressed
    # setup loader. Use this compiler's largest x64 setup engine plus a resource/
    # script/log allowance instead of guessing from the installer EXE's size.
    engines = [ISCC.parent / name for name in ('Setup.e64', 'SetupCustomStyle.e64')]
    uninstaller_reserve = max(path.stat().st_size for path in engines if path.is_file()) + 512 * 1024
    code = [f'SetArrayLength({name}, 4);' for name in ('Products', 'Components', 'Packages', 'PackageHashes', 'InstallSizes', 'PackageDestinations')]
    records = []
    for index, package in enumerate(packages):
        path = Path(package['path']).resolve()
        if not path.is_file() or not path.is_relative_to(ROOT):
            raise ValueError('Child installers must be regular files under this repository')
        product = package['product']
        expected = f'{product}Chinese-v{VERSION}-Setup.exe'
        if path.name != expected:
            raise ValueError('Unexpected child installer filename')
        hashed = digest(path)
        payload = package.get('manifest', {}).get('payload', [])
        payload_size = sum(entry['size'] for entry in payload)
        # EmberGen's support DLL is outside its runtime payload allowlist.
        if product == 'EmberGen' and not any(entry['name'].replace('\\', '/') == '.inno/support.dll' for entry in payload):
            payload_size += SUPPORT.stat().st_size
        destinations = {entry['name'].replace('/', '\\') for entry in payload}
        destinations.add('.inno\\support.dll')
        if any(';' in name for name in destinations):
            raise ValueError('Invalid child destination name')
        code.append(f'PackageDestinations[{index}] := {pascal_string(";".join(sorted(destinations)) + ";")};')
        installed_size = payload_size + uninstaller_reserve
        files.append(f'Source: "{iss_string(path)}"; DestName: "{expected}"; Flags: dontcopy')
        for name, value in [('Products', product), ('Components', product.lower()),
                            ('Packages', expected), ('PackageHashes', hashed)]:
            code.append(f'{name}[{index}] := {pascal_string(value)};')
        code.append(f'InstallSizes[{index}] := {installed_size};')
        records.append({'product': product, 'installer': expected, 'sha256': hashed,
                        'size': path.stat().st_size, 'payload_size': payload_size,
                        'uninstaller_reserve': uninstaller_reserve,
                        'installed_size_estimate': installed_size, 'payload': payload})
    with tempfile.TemporaryDirectory(prefix='suite-', dir=build) as temporary:
        stage = Path(temporary)
        files_path, code_path = stage / 'files.iss', stage / 'products.iss'
        files_path.write_text('\n'.join(files)+'\n', encoding='utf-8-sig')
        code_path.write_text('\n'.join(code)+'\n', encoding='utf-8-sig')
        command = [str(ISCC), '/DPackageVersion=' + VERSION, f'/DSuiteFiles={files_path}', f'/DSuiteCode={code_path}',
                   f'/DSuiteOutput={stage}', f'/DSupportHash={digest(SUPPORT)}',
                   f'/DSuiteIcon={ROOT / "EmberGen/source/installer/EmberGen.ico"}']
        command.extend(f'/D{record["product"]}InstallSize={record["installed_size_estimate"]}' for record in records)
        if test_mode:
            command.append('/DSuiteTest=1')
        command.append(str(ROOT / 'shared/installer/suite.iss'))
        subprocess.run(command, check=True)
        destination = output / INSTALLER_NAME
        (stage / INSTALLER_NAME).replace(destination)
        subprocess.run(['icacls', str(destination), '/inheritance:e'], check=True,
                       stdout=subprocess.DEVNULL)
    manifest = {'version': VERSION, 'test_mode': test_mode, 'installer': INSTALLER_NAME,
                'sha256': digest(destination), 'packages': records}
    (output / 'release-manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    (output / 'SHA256SUMS.txt').write_text(f'{manifest["sha256"]}  {INSTALLER_NAME}\n', encoding='utf-8')
    return destination


def main():
    argparse.ArgumentParser(description=__doc__).parse_args()
    installer = compile_suite(verified_packages(), ROOT / 'dist')
    (ROOT / 'dist/README.md').write_text((ROOT / 'docs/install_suite.md').read_text(encoding='utf-8'), encoding='utf-8')
    print('Built unified installer:', installer)


if __name__ == '__main__':
    main()
