"""Stage the same shared source for every host; retain non-dictionary files."""
from pathlib import Path
import sys
import tempfile
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import stage_dictionaries as staging


def rejects(product, output):
    try: staging.stage(product, output)
    except ValueError: return
    raise AssertionError('Unsafe or ambiguous staging accepted')


def main():
    parent = ROOT / 'shared/build/tests'
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='dictionary-stage-', dir=parent) as temporary:
        staging.ROOT = Path(temporary)
        source = staging.ROOT / 'shared/dictionaries'
        source.mkdir(parents=True)
        original = b'{"translations":{"Shape":"shape"}}'
        (source / 'dictionary_zh.json').write_bytes(original)
        for product in staging.PRODUCTS:
            output = staging.ROOT / product / 'build/out'
            dictionaries = output / 'translations'
            dictionaries.mkdir(parents=True)
            (dictionaries / 'obsolete_zh.json').write_bytes(b'old')
            (dictionaries / 'notes.txt').write_bytes(b'retained')
            assert staging.stage(product, output) == 1
            assert not (dictionaries / 'obsolete_zh.json').exists()
            assert (dictionaries / 'dictionary_zh.json').read_bytes() == original
            assert (source / 'dictionary_zh.json').read_bytes() == original
            assert (dictionaries / 'notes.txt').read_bytes() == b'retained'
            rejects(product, source)
            duplicate = source / 'unexpected_zh.json'
            duplicate.write_bytes(b'conflict')
            rejects(product, output)
            assert (dictionaries / 'dictionary_zh.json').read_bytes() == original
            duplicate.unlink()
        rejects('UnknownProduct', staging.ROOT / 'unknown/build/out')
    print('PASS: identical shared dictionary in four targets, stale file cleanup, source and notes retained, unsafe paths rejected')


if __name__ == '__main__':
    main()
