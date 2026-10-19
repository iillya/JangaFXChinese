"""Package allowlisted runtime files with Inno Setup. Build-time Python only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
DEFAULT_ISCC = ROOT.parents[1] / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'


def iss_string(value):
    value = str(value)
    if any(c in value for c in '\r\n\0"{}'):
        raise ValueError(f"Unsupported Inno path: {value!r}")
    return value


def pascal_string(value):
    value = str(value)
    if any(c in value for c in '\r\n\0'):
        raise ValueError('Invalid Pascal literal')
    return "'" + value.replace("'", "''") + "'"


def payload_entries(runtime_dir=None):
    cfg = json.loads((HERE / 'installer_product.json').read_text(encoding='utf-8'))
    entries = []
    payload = dict(cfg['payload'])
    dictionaries = sorted((ROOT.parent / 'shared/dictionaries').glob('*_zh.json'))
    if [path.name for path in dictionaries] != ['dictionary_zh.json']:
        raise ValueError('Expected one formal shared dictionary')
    for dictionary in dictionaries:
        name = 'translations/' + dictionary.name
        relative = '../' + dictionary.relative_to(ROOT.parent).as_posix()
        if name in payload and payload[name] != relative:
            raise ValueError(f'Conflicting dictionary payload: {name}')
        payload[name] = relative
    for name, relative in payload.items():
        if not re.fullmatch(r'[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*', name) or '..' in name.split('/'):
            raise ValueError('Unsafe payload destination')
        source = ROOT / relative
        if runtime_dir and name in ('EmberGenChineseHook.dll', 'EmberGenChineseLauncher.exe'):
            source = runtime_dir / name
        if source.is_symlink() or not source.is_file() or not source.resolve().is_relative_to(ROOT.parent):
            raise ValueError(f'Unsafe/missing payload: {source}')
        data = source.read_bytes()
        if name == 'EmberGenChineseHook.dll' and b'EmberGenChineseProfileBuild\0' in data:
            raise ValueError('Diagnostic hook DLL cannot be packaged; rebuild without EMBERGEN_PROFILE_BUILD.')
        if name == 'EmberGenChineseLauncher.exe' and b'EmberGenChineseDiagnosticLauncher\0' in data:
            raise ValueError('Diagnostic launcher cannot be packaged; rebuild without EMBERGEN_PROFILE_BUILD.')
        entries.append((name.replace('/', '\\'), source, hashlib.sha256(data).hexdigest()))
    names = [name.casefold() for name, _, _ in entries]
    if len(names) != len(set(names)) or not any(n.endswith('_zh.json') for n in names):
        raise ValueError('Duplicate payload or missing dictionary')
    return entries


def includes(entries):
    files, code = [], [f'SetArrayLength(PayloadNames, {len(entries)});']
    for index, (name, source, digest) in enumerate(entries):
        parent, filename = name.rsplit('\\', 1) if '\\' in name else ('', name)
        target = '{app}\\ChineseLauncher' + ('\\' + parent if parent else '')
        files.append(f'Source: "{iss_string(source)}"; DestDir: "{target}"; '
                     f'DestName: "{iss_string(filename)}"; Flags: ignoreversion')
        code.append(f'PayloadNames[{index}] := {pascal_string(name)};')
    return '\n'.join(files) + '\n', '\n'.join(code) + '\n'


def refresh_release_icon(installer):
    """Invalidate Explorer's view after replacing an installer at the same path."""
    if os.name != 'nt':
        return
    import ctypes
    from ctypes import wintypes
    notify = ctypes.WinDLL('shell32').SHChangeNotify
    notify.argtypes = [wintypes.LONG, wintypes.UINT, wintypes.LPCWSTR, wintypes.LPCWSTR]
    notify.restype = None
    # SHCNF_PATHW | SHCNF_FLUSH; refresh only this file and its containing folder.
    notify(0x00002000, 0x1005, str(installer), None)  # SHCNE_UPDATEITEM
    notify(0x00001000, 0x1005, str(installer.parent), None)  # SHCNE_UPDATEDIR


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--iscc', type=Path, default=os.environ.get('INNO_ISCC', DEFAULT_ISCC))
    # Keep the release version fixed; change it only at the user's explicit request.
    parser.add_argument('--version', default=(ROOT.parent / 'RELEASE_VERSION').read_text(encoding='ascii').strip())
    parser.add_argument('--runtime-dir', type=Path, help='Use an alternate runtime build under this project')
    parser.add_argument('--test-mode', action='store_true')
    args = parser.parse_args()
    if not re.fullmatch(r'\d+\.\d+\.\d+(?:\.\d+)?', args.version): parser.error('Invalid version')
    if not args.iscc.is_file(): parser.error('Inno Setup 7.1 is missing; set INNO_ISCC.')
    cfg = json.loads((HERE / 'installer_product.json').read_text(encoding='utf-8'))
    support = ROOT / 'build/inno/support.dll'
    if not support.is_file(): parser.error('Build support.dll first: source/tools/build_installer.bat')
    if any(name.encode() + b'\0' not in support.read_bytes() for name in (
            'CheckProductTargetEx', 'StopProductProcesses', 'QueryProductProcesses', 'ReportInstallProgress')):
        parser.error('Rebuild installer support.dll: required installer exports missing')
    entries = payload_entries(args.runtime_dir.resolve() if args.runtime_dir else None)
    current_dictionaries = ';' + ';'.join(name.rsplit('\\', 1)[-1].casefold()
        for name, _, _ in entries if name.startswith('translations\\') and
        name.endswith('_zh.json')) + ';'
    files, code = includes(entries)
    build = ROOT / 'build/inno'
    with tempfile.TemporaryDirectory(prefix='package-', dir=build) as temporary:
        stage = Path(temporary)
        files_path, code_path = stage / 'payload.iss', stage / 'payload-code.iss'
        files_path.write_text(files, encoding='utf-8-sig')
        code_path.write_text(code, encoding='utf-8-sig')
        command = [str(args.iscc), f'/DPayloadInclude={files_path}', f'/DPayloadCode={code_path}',
                   f'/DSupportDll={support}', f'/DPackageOutput={stage}', f'/DPackageVersion={args.version}',
                   '/DCurrentDictionaryNames=' + current_dictionaries.replace("'", "''")]
        if args.test_mode: command.append('/DTestMode=1')
        command.append(str(HERE / (cfg['id'] + '.iss')))
        subprocess.run(command, check=True, cwd=HERE)
        target = build / 'test-package' if args.test_mode else ROOT / 'dist'
        target.mkdir(parents=True, exist_ok=True)
        compiled_name = cfg['id'] + 'Installer.exe'
        release_name = f"{cfg['id']}-v{args.version}-Setup.exe"
        destination = target / (compiled_name if args.test_mode else release_name)
        os.replace(stage / compiled_name, destination)
        # A sandbox build can leave Inno's temporary owner-only DACL on the
        # moved file. Restore normal access inherited from the release folder.
        subprocess.run(['icacls', str(destination), '/inheritance:e'],
                       check=True, stdout=subprocess.DEVNULL)
    manifest = {'version': args.version, 'test_mode': args.test_mode, 'installer': str(destination),
                'sha256': hashlib.sha256(destination.read_bytes()).hexdigest(),
                'payload': [{'name': name, 'size': source.stat().st_size, 'sha256': digest} for name, source, digest in entries]}
    (build / ('test-manifest.json' if args.test_mode else 'manifest.json')).write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    if not args.test_mode:
        # Public release metadata contains no local workstation paths.
        release = {**manifest, 'installer': destination.name}
        (target / 'release-manifest.json').write_text(json.dumps(release, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        (target / 'SHA256SUMS.txt').write_text(f"{manifest['sha256']}  {destination.name}\n", encoding='utf-8')
        # The standalone release does not include the source tree or its relative links.
        readme = (ROOT / 'README.md').read_text(encoding='utf-8')
        readme = readme.split('\n源码、构建和诊断说明见 ', 1)[0].rstrip() + '\n'
        readme = readme.replace('`dist/EmberGenChinese-v1.0.0-Setup.exe`', f'`{destination.name}`')
        (target / 'README.md').write_text(readme, encoding='utf-8')
        refresh_release_icon(destination)
    print(f'Built Inno Setup package: {destination}')


if __name__ == '__main__':
    main()


