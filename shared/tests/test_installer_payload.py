"""Reject diagnostic DLLs and stale dictionaries before creating installers."""
import importlib.util
from pathlib import Path
import shutil
import tempfile


ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    'sibling_installer', ROOT / 'tools/build_sibling_installers.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


def rejects(product, stage, expected_message):
    try:
        installer.validate_payload(product, stage)
    except ValueError as error:
        assert expected_message in str(error), error
    else:
        raise AssertionError(f'{product}: invalid payload accepted')


def main():
    test_root = ROOT / 'shared/build/tests'
    test_root.mkdir(parents=True, exist_ok=True)
    for product in ('GeoGen', 'IlluGen', 'LiquiGen'):
        source = ROOT / product / 'build/out'
        installer.validate_payload(product, source)
        with tempfile.TemporaryDirectory(prefix='payload-', dir=test_root) as temporary:
            stage = Path(temporary)
            shutil.copy2(source / 'JangaFXChineseHook.dll', stage)
            shutil.copy2(source / f'{product}ChineseLauncher.exe', stage)
            shutil.copy2(source / 'support.dll', stage)
            shutil.copytree(source / 'translations', stage / 'translations')
            hook = stage / 'JangaFXChineseHook.dll'
            hook.write_bytes(hook.read_bytes() + installer.DIAGNOSTIC_MARKER)
            rejects(product, stage, 'diagnostic hook')
            shutil.copy2(source / 'JangaFXChineseHook.dll', hook)
            original_root = installer.ROOT
            fixture = stage / 'fixture'
            formal = fixture / product / 'source/dictionaries'
            formal.mkdir(parents=True)
            for path in (stage / 'translations').glob('*_zh.json'):
                shutil.copy2(path, formal / path.name)
            extra = stage / 'translations/custom_zh.json'
            extra.write_text('{"translations":{"Custom":"自定义"}}', encoding='utf-8')
            shutil.copy2(extra, formal / extra.name)
            try:
                installer.ROOT = fixture
                installer.validate_payload(product, stage)
            finally:
                installer.ROOT = original_root
                extra.unlink()
            dictionary = next((stage / 'translations').glob('*_zh.json'))
            dictionary.write_bytes(dictionary.read_bytes() + b' ')
            rejects(product, stage, 'stale staged dictionary')
        print(f'PASS: {product} release payload, diagnostic and stale-file rejection')


if __name__ == '__main__':
    main()
