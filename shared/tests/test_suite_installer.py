"""Exercise real suite selection/preflight/error handling with isolated child installers.

Fixture children never register an application, touch real products or run a host.
"""
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import build_suite_installer as suite


def compile_child(product, folder):
    script = folder / (product + '.iss')
    script.write_text(f'''[Setup]
AppId={product}.SuiteFixture
AppName=Suite child fixture
AppVersion={suite.VERSION}
DefaultDirName={{tmp}}\\suite-fixture
DisableDirPage=yes
DisableProgramGroupPage=yes
Uninstallable=no
PrivilegesRequired=lowest
OutputDir={folder}
OutputBaseFilename={product}Chinese-v{suite.VERSION}-Setup
SetupArchitecture=x64
Compression=none
[Tasks]
Name: "desktopicon"; Description: "fixture desktop"
Name: "startmenuicon"; Description: "fixture start menu"
Name: "fileassociation"; Description: "fixture association"
[Files]
Source: "{folder / 'marker.txt'}"; DestDir: "{{app}}"; DestName: "suite-test-marker.txt"
[Code]
var ProgressAccepted: Boolean;
function ReportInstallProgress(Channel: String; Current, Maximum: Integer): Boolean;
external 'ReportInstallProgress@{suite.SUPPORT} stdcall setuponly delayload';
procedure CurInstallProgressChanged(Current, Maximum: Integer);
var Channel: String;
begin
  Channel := ExpandConstant('{{param:SUITEPROGRESS|}}');
  if Channel <> '' then
    if ReportInstallProgress(Channel, Current, Maximum) then ProgressAccepted := True;
end;
function InitializeSetup: Boolean;
begin
  Result := not FileExists(ExpandConstant('{{param:DIR|}}') + '\\fail-child');
end;
procedure CurStepChanged(Step: TSetupStep);
var RecordFile: String; Count: Integer;
begin
  if Step <> ssPostInstall then Exit;
  RecordFile := ExpandConstant('{{app}}\\child-record.ini');
  Count := GetIniInt('Result', 'Count', 0, 0, 100, RecordFile);
  SetIniInt('Result', 'Count', Count + 1, RecordFile);
  SetIniString('Result', 'Tasks', ExpandConstant('{{param:TASKS|}}'), RecordFile);
  SetIniString('Result', 'Directory', ExpandConstant('{{app}}'), RecordFile);
  SetIniString('Result', 'Force', ExpandConstant('{{param:FORCEINSTALL|}}'), RecordFile);
  if ProgressAccepted then SetIniString('Result', 'Progress', 'accepted', RecordFile);
end;
''', encoding='utf-8-sig')
    subprocess.run([str(suite.ISCC), str(script)], check=True, stdout=subprocess.DEVNULL)
    return folder / f'{product}Chinese-v{suite.VERSION}-Setup.exe'


def stub_host(path):
    data = bytearray(128)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 0x3c, 64)
    data[64:68] = b'PE\0\0'
    struct.pack_into('<H', data, 68, 0x8664)
    path.write_bytes(data)


def main():
    sys.stdout.reconfigure(errors='backslashreplace')
    parent = ROOT / 'shared/build/tests'
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='suite-lifecycle-', dir=parent) as temporary:
        fixture = Path(temporary).resolve()
        assert fixture.is_relative_to(parent.resolve())
        children = fixture / 'children'
        children.mkdir()
        (children / 'marker.txt').write_text('isolated fixture', encoding='utf-8')
        packages = [
            {
                'product': product,
                'path': compile_child(product, children),
                'manifest': {'payload': [{'name': f'{product}ChineseLauncher.exe', 'size': 1}]},
            }
            for product in suite.PRODUCTS
        ]
        installer = suite.compile_suite(packages, fixture / 'out', test_mode=True)

        def run_case(name, selected, tasks='', invalid=False, failing=False, running=False,
                     force=False, conflict=False, locked=False, custom=False):
            case = fixture / name / '节点 工程'
            hosts = {}
            for product in suite.PRODUCTS:
                directory = case / product
                directory.mkdir(parents=True)
                host = directory / (product + '.exe')
                stub_host(host)
                hosts[product] = directory
            processes = []
            if running:
                for product in ('GeoGen', 'LiquiGen'):
                    host = hosts[product] / (product + '.exe')
                    shutil.copy2(parent / 'test_startup_support.exe', host)
                    processes.append(subprocess.Popen([str(host)], creationflags=0x4 | 0x08000000))
                unrelated = case / 'unrelated'
                unrelated.mkdir()
                shutil.copy2(parent / 'test_startup_support.exe', unrelated / 'GeoGen.exe')
                processes.append(subprocess.Popen([str(unrelated / 'GeoGen.exe')], creationflags=0x4 | 0x08000000))
            tree = hosts['GeoGen'] / 'ChineseLauncher'
            if custom:
                (tree / 'translations').mkdir(parents=True)
                (tree / 'translations/personal_zh.json').write_text('preserve', encoding='utf-8')
            if conflict or locked:
                tree.mkdir(exist_ok=True)
                launcher = tree / 'GeoGenChineseLauncher.exe'
                shutil.copy2(parent / 'test_startup_support.exe', launcher)
                if locked:
                    (tree / '.inno').mkdir()
                    (tree / '.inno/install-state.ini').write_text(
                        '[Install]\nOwner=GeoGenChinese.Inno\n', encoding='utf-8')
                    processes.append(subprocess.Popen([str(launcher)], creationflags=0x4 | 0x08000000))
            original = {p: suite.digest(d / (p + '.exe')) for p, d in hosts.items()}
            if invalid:
                (hosts['IlluGen'] / 'IlluGen.exe').unlink()
            if failing:
                (hosts['GeoGen'] / 'fail-child').write_text('stop fixture child', encoding='utf-8')
            args = [str(installer), '/SP-', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
                    '/TASKS=' + tasks, '/TESTLOGDIR=' + str(case / 'logs'), '/LOG=' + str(case / 'suite.log')]
            if selected is not None:
                args.append('/COMPONENTS=' + selected)
            args.extend(f'/{p}DIR={d}' for p, d in hosts.items())
            if force: args.append('/FORCEINSTALL')
            try:
                result = subprocess.run(args, timeout=60)
                if running:
                    should_close = locked and force and not invalid and not conflict
                    if should_close:
                        assert processes[0].wait(timeout=5) != 0, name
                        assert processes[-1].wait(timeout=5) != 0, name
                    else:
                        assert processes[0].poll() is None, name
                    assert processes[1].poll() is None and processes[2].poll() is None, name
            finally:
                for process in processes:
                    if process.poll() is None: process.terminate()
                    process.wait(timeout=5)
            blocked = (locked and not force) or conflict
            if custom:
                assert (tree / 'translations/personal_zh.json').read_text('utf-8') == 'preserve'
            if result.returncode != 0 and not invalid and not failing and not blocked and selected != '':
                for log in [case / 'suite.log', *sorted((case / 'logs').glob('*.log'))]:
                    if log.exists():
                        log_bytes = log.read_bytes()
                        encoding = 'utf-16' if log_bytes.startswith(b'\xff\xfe') else 'mbcs'
                        print(log.name, log_bytes.decode(encoding, errors='replace')[-6000:])
            installed = {p for p, d in hosts.items() if (d / 'suite-test-marker.txt').exists()}
            expected = ({'EmberGen'} if failing else set()) if invalid or failing or blocked or selected == '' else (
                set(suite.PRODUCTS) if selected is None else {p for p in suite.PRODUCTS if p.lower() in selected.split(',')})
            assert installed == expected, (name, result.returncode, installed, expected)
            assert (result.returncode == 0) == (not invalid and not failing and not blocked and selected != ''), (name, result.returncode)
            for product in installed:
                record_bytes = (hosts[product] / 'child-record.ini').read_bytes()
                record = record_bytes.decode('utf-16' if record_bytes.startswith(b'\xff\xfe') else 'mbcs')
                assert f'Tasks={tasks}' in record and f'Directory={hosts[product]}' in record
                assert 'Count=1' in record and 'Progress=accepted' in record, record
            if installed and not failing:
                raw = (case / 'suite.log').read_bytes()
                log = raw.decode('utf-16' if raw.startswith(b'\xff\xfe') else 'utf-8-sig')
                progress = [int(value) for value in re.findall(r'Child progress: (\d+)', log)]
                assert len(progress) == len(installed) and progress[-1] == 65534, (name, progress)
                assert progress == sorted(progress), (name, progress)
            for product, directory in hosts.items():
                if invalid and product == 'IlluGen':
                    continue
                assert suite.digest(directory / (product + '.exe')) == original[product]
            print(f'PASS: {name}; products={sorted(installed)}, exit={result.returncode}')

        run_case('selected-one', 'geogen', 'startmenuicon')
        run_case('detected-all', None, 'desktopicon,startmenuicon,fileassociation')
        run_case('invalid-preflight', 'embergen,geogen,illugen', invalid=True)
        run_case('child-failure', 'embergen,geogen,illugen,liquigen', failing=True)
        run_case('empty-selection', '')
        run_case('running-without-overlap', 'geogen', running=True)
        run_case('locked-without-consent', 'geogen', running=True, locked=True)
        run_case('locked-with-force-consent', 'geogen', running=True, force=True, locked=True)
        run_case('force-invalid-preflight', 'geogen,illugen', running=True, force=True, locked=True, invalid=True)
        run_case('force-unowned-target', 'geogen', running=True, force=True, conflict=True)
        run_case('custom-dictionary-no-conflict', 'geogen', custom=True)
    print('PASS: unified installer selection, auto-detection, Unicode paths, tasks, complete preflight and child failures')


if __name__ == '__main__':
    main()
