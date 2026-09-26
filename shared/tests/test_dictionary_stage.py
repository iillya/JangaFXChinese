"""Verify obsolete staging files disappear without touching source or user files."""
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import stage_dictionaries as staging


def rejects(product, output):
    try:
        staging.stage(product, output)
    except ValueError:
        return
    raise AssertionError('Unsafe or ambiguous staging accepted')


def main():
    temporary_parent = ROOT / 'shared/build/tests'
    temporary_parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='dictionary-stage-', dir=temporary_parent) as temporary:
        staging.ROOT = Path(temporary)
        for product in staging.PRODUCTS:
            source = staging.ROOT / product / 'source/dictionaries'
            source.mkdir(parents=True)
            original = b'{"translations":{"Shape":"shape"}}'
            (source / 'custom_zh.json').write_bytes(original)
            output = staging.ROOT / product / 'build/out'
            dictionaries = output / 'translations'
            dictionaries.mkdir(parents=True)
            (dictionaries / 'obsolete_zh.json').write_bytes(b'old')
            (dictionaries / 'notes.txt').write_bytes(b'retained')
            assert staging.stage(product, output) == 1
            assert not (dictionaries / 'obsolete_zh.json').exists()
            assert (dictionaries / 'custom_zh.json').read_bytes() == original
            assert (source / 'custom_zh.json').read_bytes() == original
            assert (dictionaries / 'notes.txt').read_bytes() == b'retained'
            rejects(product, source)
            if product != 'EmberGen':
                common = staging.ROOT / 'shared/dictionaries'
                common.mkdir(parents=True, exist_ok=True)
                duplicate = common / 'CUSTOM_zh.json'
                duplicate.write_bytes(b'conflict')
                rejects(product, output)
                assert (dictionaries / 'custom_zh.json').read_bytes() == original
                duplicate.unlink()
        rejects('UnknownProduct', staging.ROOT / 'unknown/build/out')
    print('PASS: four staging targets, stale suffix removal, source preservation, collision and path rejection')


if __name__ == '__main__':
    main()
