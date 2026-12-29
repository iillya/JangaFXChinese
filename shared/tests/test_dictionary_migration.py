"""Exercise post-install migration with a newly shipped former legacy name."""
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ISCC = ROOT.parent / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    test_root = ROOT / 'shared/build/tests'
    test_root.mkdir(parents=True, exist_ok=True)
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    with tempfile.TemporaryDirectory(prefix='dictionary-migration-', dir=test_root) as temporary:
        fixture = Path(temporary)
        sources = fixture / 'payload'
        sources.mkdir()
        current = ('dictionary_zh.json', 'dictionary_display_enums_zh.json', 'dictionary_ui_zh.json')
        for name in current:
            (sources / name).write_text('{"current":"保留"}\n', encoding='utf-8')
        include = ROOT / 'shared/installer/dictionary_migration.iss'
        paths = include.with_name('install_paths.iss')
        support = ROOT / 'EmberGen/build/inno/support.dll'
        for product in ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen'):
            destination = fixture / product
            dictionaries = destination / 'translations'
            dictionaries.mkdir(parents=True)
            for name in current:
                (dictionaries / name).write_text('{"old":"旧版"}', encoding='utf-8')
            retired = dictionaries / 'dictionary_coverage_zh.json'
            custom = dictionaries / 'dictionary_user_zh.json'
            retired.write_text('{"old":"可备份"}', encoding='utf-8')
            custom.write_text('{"custom":"用户保留"}', encoding='utf-8')
            old_digest, custom_digest = digest(retired), digest(custom)
            script = fixture / (product + '.iss')
            script.write_text(f'''[Setup]
AppName=Dictionary migration regression
SetupArchitecture=x64
AppVersion=1.0.0
DefaultDirName={destination}
AppendDefaultDirName=no
DisableDirPage=yes
DisableProgramGroupPage=yes
Uninstallable=no
CreateAppDir=yes
PrivilegesRequired=lowest
OutputDir={fixture}
OutputBaseFilename={product}-fixture
CloseApplications=no
RestartApplications=no
[Files]
Source: "{support}"; Flags: dontcopy
Source: "{sources}\\*_zh.json"; DestDir: "{{app}}\\translations"; Flags: ignoreversion
[Code]
function InstallRoot: String;
begin
  Result := ExpandConstant('{{app}}');
end;
#define ManagedPathLibrary "support.dll"
#include "{paths}"
#include "{include}"
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then MigrateLegacyDictionaries('{product}');
end;
''', encoding='utf-8-sig')
            subprocess.run([str(ISCC), '/Q', '/DTestMode=1',
                            '/DCurrentDictionaryNames=;' + ';'.join(current) + ';', str(script)],
                           check=True, startupinfo=startup)
            installer = fixture / (product + '-fixture.exe')
            for _ in range(2):
                subprocess.run([str(installer), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'],
                               check=True, startupinfo=startup)
                for name in current:
                    assert digest(dictionaries / name) == digest(sources / name), (product, name)
                assert digest(custom) == custom_digest, product
                assert not retired.exists(), product
            backups = list((destination / '.inno/backups').glob('*/dictionary_coverage_zh.json'))
            assert len(backups) == 1 and digest(backups[0]) == old_digest, product
            assert not list((destination / '.inno/backups').glob('*/dictionary_display_enums_zh.json'))
            print(product + ': current payload preserved, old dictionary verified and archived, repeat install passed')


if __name__ == '__main__':
    main()
