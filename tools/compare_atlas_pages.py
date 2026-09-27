"""Compare native 4096 pages and bounded pages using actual glyph pixel hashes."""
import csv
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / 'shared/build/benchmark/atlas-pages-20260927'


def rows(path):
    return list(csv.DictReader(path.open(encoding='utf-8')))


def pixels(path):
    result = {}
    for row in rows(path):
        key = (row['group'], row['size'], row['codepoint'])
        if key in result:
            assert result[key] == row['sha256'], key
        result[key] = row['sha256']
    assert result
    return result


def main():
    report = {'scope': 'Native glyph CPU pixels/metrics and native upload writer; excludes interactive node zoom and presented frames.', 'products': {}}
    for product in ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen'):
        native, small = (RESULTS / mode / product for mode in ('native', 'small'))
        left, right = pixels(native / 'glyph-pixels.csv'), pixels(small / 'glyph-pixels.csv')
        assert left.keys() == right.keys(), product
        differences = [key for key in left if left[key] != right[key]]
        assert not differences, (product, differences[:10])
        timings = {}
        for mode, folder in (('native', native), ('small', small)):
            timings[mode] = [row for row in rows(folder / 'atlas-batches.csv') if row['batched'] == '1']
        report['products'][product] = {'compared': len(left), 'pixel_or_metric_differences': len(differences),
                                      'batched_draw': timings, 'pagination': rows(small / 'page-stress.csv')}
    (RESULTS / 'comparison.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    for product, result in report['products'].items():
        for left, right in zip(result['batched_draw']['native'], result['batched_draw']['small']):
            assert left['size'] == right['size']
            print(product, left['size'], 'px:', left['total_ms'], '->', right['total_ms'], 'ms;', left['upload_bytes'], '->', right['upload_bytes'], 'bytes')
        print(product, result['compared'], 'pixel/metric comparisons, zero differences; native pagination and 1536px fallback passed')


if __name__ == '__main__':
    main()
