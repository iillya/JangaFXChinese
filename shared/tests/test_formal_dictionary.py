"""Verify shared source routing, product scopes and lossless migration."""
import json
from pathlib import Path
import sys
import tempfile
import subprocess
from unittest import mock
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import formal_dictionary as formal
from unify_dictionaries import consolidate, merge


def main():
    sample = {p: {'translations': {'Same':'同名', 'Amount': '数量' if p == 'EmberGen' else '强度'},
                  'templates': {'Frame %d':'帧 %d'}} for p in formal.PRODUCTS}
    combined = consolidate(sample)
    assert len(combined['translations']) == 2
    assert formal.resolve(combined, 'EmberGen')['translations']['Amount'] == '数量'
    assert formal.resolve(combined, 'GeoGen')['translations']['Amount'] == '强度'
    original_root = formal.ROOT
    with tempfile.TemporaryDirectory(dir=ROOT / 'shared/build/tests') as temporary:
        formal.ROOT = Path(temporary)
        target = formal.dictionary_path()
        target.parent.mkdir(parents=True)
        target.write_text(json.dumps(combined), encoding='utf-8')
        formal.save_dictionary(formal.ROOT / 'GeoGen/source/dictionaries/old_split_zh.json',
                               {'translations': {'Shape': '形状'}})
        assert not (formal.ROOT / 'GeoGen/source/dictionaries').exists()
        for product in formal.PRODUCTS:
            assert formal.load_dictionary(product)['translations']['Shape'] == '形状'
        before = target.read_bytes()
        for path, additions in (
            (formal.ROOT / 'shared/dictionaries/custom_zh.json', {'translations': {'Amount':'数量'}}),
            (formal.ROOT / 'GeoGen/source/dictionaries/x_zh.json', {'translations': {'Amount':'错误'}}),
            (formal.ROOT / 'GeoGen/source/dictionaries/x_zh.json', {'translations': {'Blank':''}})):
            try:
                formal.save_dictionary(path, additions)
            except ValueError:
                pass
            else:
                raise AssertionError('Conflicting or invalid review accepted')
            assert target.read_bytes() == before
        formal.save_dictionary(formal.ROOT / 'EmberGen/source/dictionaries/x_zh.json',
                               {'translations': {'Amount':'数量'}})
        assert formal.load_dictionary('GeoGen')['translations']['Amount'] == '强度'
        original_time = target.stat().st_mtime_ns
        formal.save_dictionary(formal.ROOT / 'EmberGen/source/dictionaries/x_zh.json',
                               {'translations': {'Amount':'数量'}})
        assert target.stat().st_mtime_ns == original_time
        real_replace = Path.replace
        sharing_failures = 0
        def temporarily_locked(source, destination):
            nonlocal sharing_failures
            if sharing_failures < 2:
                sharing_failures += 1
                raise OSError(13, 'sharing violation', str(source), 32)
            return real_replace(source, destination)
        with mock.patch.object(Path, 'replace', temporarily_locked):
            formal.save_dictionary(formal.dictionary_path(),
                                   {'translations': {'Transient lock': '短暂占用'}})
        assert sharing_failures == 2
        assert formal.load_dictionary('GeoGen')['translations']['Transient lock'] == '短暂占用'
        command = '''import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import formal_dictionary as f
f.ROOT = Path(sys.argv[2])
for i in range(12):
    f.save_dictionary(f.dictionary_path(), {'translations': {"Concurrent " + sys.argv[3] + " " + str(i): "checked"}})
'''
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        workers = [subprocess.Popen([sys.executable, '-c', command, str(ROOT / 'tools'), str(formal.ROOT), str(i)],
                                    startupinfo=startup) for i in range(4)]
        assert all(worker.wait(timeout=30) == 0 for worker in workers)
        actual = formal.load_dictionary('GeoGen')['translations']
        assert all(f'Concurrent {p} {i}' in actual for p in range(4) for i in range(12))
        assert not list(target.parent.glob('.dictionary-*.tmp'))
    formal.ROOT = original_root
    assert list((ROOT / 'shared/dictionaries').glob('*_zh.json')) == [formal.dictionary_path()]
    for product in formal.PRODUCTS:
        assert not list((ROOT / product / 'source/dictionaries').glob('*_zh.json'))
    archive_root = ROOT / 'shared/build/archive'
    for archive in sorted(archive_root.glob('dictionaries-before-*')):
        for product in formal.PRODUCTS:
            paths = sorted((archive / product).glob('*_zh.json'))
            if not paths:
                continue
            if product != 'EmberGen': paths += sorted((archive / 'shared').glob('*_zh.json'))
            old = merge(paths, product)
            actual = formal.load_dictionary(product)
            for kind in ('translations', 'templates'):
                for key, value in old.get(kind, {}).items():
                    assert actual[kind].get(key) == value, (archive.name, product, kind, key)
    print('PASS: shared scopes, conflict rollback, unchanged-write bypass, concurrent review batches, every archived translation/template')


if __name__ == '__main__':
    main()
