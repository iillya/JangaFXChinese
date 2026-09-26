"""Ensure review tools cannot split or overwrite the consolidated dictionaries."""
import json
from pathlib import Path
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import formal_dictionary as formal
from unify_dictionaries import merge


def main():
    with tempfile.TemporaryDirectory(dir=ROOT / 'shared/build/tests') as temporary:
        formal.ROOT = Path(temporary)
        original = {'id': 'test', 'language': 'zh-CN', 'translations': {'Node': '节点'},
                    'templates': {'Frame: %d': '帧：%d'}}
        for product in formal.PRODUCTS:
            folder = formal.ROOT / product / 'source/dictionaries'
            folder.mkdir(parents=True)
            (folder / 'dictionary_zh.json').write_text(json.dumps(original), encoding='utf-8')
        formal.save_dictionary(formal.ROOT / 'GeoGen/source/dictionaries/old_split_zh.json',
                               {'translations': {'Shape': '形状'}})
        folder = formal.ROOT / 'GeoGen/source/dictionaries'
        assert len(list(folder.glob('*_zh.json'))) == 1
        data = json.loads((folder / 'dictionary_zh.json').read_text(encoding='utf-8'))
        assert data['translations'] == {'Node': '节点', 'Shape': '形状'}
        assert data['templates'] == original['templates']
        formal.save_dictionary(formal.ROOT / 'shared/dictionaries/legacy_zh.json',
                               {'translations': {'Port': '端口'}})
        for product in formal.PRODUCTS[1:]:
            path = formal.ROOT / product / 'source/dictionaries/dictionary_zh.json'
            assert json.loads(path.read_text(encoding='utf-8'))['translations']['Port'] == '端口'
        before = (folder / 'dictionary_zh.json').read_bytes()
        try:
            formal.save_dictionary(formal.ROOT / 'shared/dictionaries/conflict_zh.json',
                                   {'translations': {'Shape': '错误覆盖'}})
        except ValueError:
            pass
        else:
            raise AssertionError('Conflicting review accepted')
        assert before == (folder / 'dictionary_zh.json').read_bytes()
        for product in ('IlluGen', 'LiquiGen'):
            path = formal.ROOT / product / 'source/dictionaries/dictionary_zh.json'
            assert 'Shape' not in json.loads(path.read_text(encoding='utf-8'))['translations']
    # The migration's complete backup provides an independent before/after
    # comparison, including templates rather than merely counting source keys.
    archive = ROOT / 'shared/build/archive/dictionaries-before-unify-20260926'
    if archive.exists():
        for product in formal.PRODUCTS:
            inputs = list((archive / product).glob('*_zh.json'))
            if product != 'EmberGen': inputs += list((archive / 'shared').glob('*_zh.json'))
            expected = merge(inputs, product)
            actual = json.loads((ROOT / product / 'source/dictionaries/dictionary_zh.json').read_text(encoding='utf-8'))
            assert actual == expected
    print('PASS: one file per product, shared reviewed additions, conflict rollback, all old translations/templates preserved')


if __name__ == '__main__':
    main()
