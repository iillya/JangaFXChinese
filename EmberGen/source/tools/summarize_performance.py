"""Summarize a bounded diagnostic capture; timings are inclusive wall time, not CPU time."""
import argparse
import csv
import json
from pathlib import Path

EVENTS = {
    'lookup': ('词典与动态模板查询', True),
    'host_convert': ('未替换文字的原生转换', True),
    'host_wrap': ('译文原生换行', True),
    'layout_build': ('中文换行计划构建', False),
    'font_init': ('原生字体初始化及替换入口', False),
    'chinese_convert': ('译文原生文字转换', True),
    'glyph_lookup': ('原生字形查找与生成', True),
    'added_menu': ('附加按钮与交互处理', False),
    'glyph_new': ('首次字形生成（含原生分配与图集写入）', False),
    'glyph_existing_index': ('字形索引复用或未生成返回', False),
}


def summarize(rows, start=0, end=float('inf')):
    rows = [r for r in rows if start <= float(r.get('elapsed_seconds', r['second'])) <= end]
    if len(rows) < 2:
        raise ValueError('需要所选时间范围内至少两行完整数据')
    first, last = rows[0], rows[-1]
    elapsed = lambda r: float(r.get('elapsed_seconds', r['second']))
    delta = lambda a, b, key: max(0, int(b[key]) - int(a[key]))
    duration = elapsed(last) - elapsed(first)
    if duration <= 0:
        raise ValueError('采样时长无效')
    frequency = int(last['qpc_frequency'])
    if frequency <= 0:
        raise ValueError('计时器频率无效')
    events = {}
    for name, (label, sampled) in EVENTS.items():
        if name + '_calls' not in last:
            continue
        if name in ('glyph_new', 'glyph_existing_index') and last.get('glyph_build_profile_available') != '1':
            continue
        if name == 'glyph_lookup' and last.get('glyph_lookup_profile_available') == '0':
            continue
        calls = delta(first, last, name + '_calls')
        samples = delta(first, last, name + '_samples')
        observed = delta(first, last, name + '_ticks') * 1000 / frequency
        # Interval estimates are preferable to weighting an entire mixed workload
        # with a single mean. A zero-sample interval is explicitly not estimated.
        estimated, peaks, unsampled = 0.0, [], 0
        for a, b in zip(rows, rows[1:]):
            count = delta(a, b, name + '_calls')
            n = delta(a, b, name + '_samples')
            ticks = delta(a, b, name + '_ticks')
            span = elapsed(b) - elapsed(a)
            if sampled and count and not n:
                unsampled += count
                continue
            ms = ticks * 1000 / frequency * (count / n if sampled and n else 1)
            estimated += ms
            if span > 0:
                peaks.append({'end_seconds': elapsed(b), 'ms_per_second': ms / span})
        events[name] = {
            'label': label, 'sampled': sampled, 'calls': calls, 'samples': samples,
            'observed_ms': observed, 'estimated_inclusive_ms': estimated,
            'estimated_ms_per_second': estimated / duration,
            'calls_per_second': calls / duration,
            # CSV maxima are cumulative. They cannot be attributed to a selected
            # subrange, and sampled maxima can miss the actual worst call.
            'capture_observed_max_ms': int(last[name + '_max_ticks']) * 1000 / frequency,
            'calls_in_intervals_without_samples': unsampled,
            'busiest_intervals': sorted(peaks, key=lambda p: p['ms_per_second'], reverse=True)[:3],
        }
    cpu_ms = delta(first, last, 'process_cpu_100ns') / 10000
    return {
        'range_seconds': [elapsed(first), elapsed(last)], 'duration_seconds': duration,
        'whole_process_cpu_ms': cpu_ms,
        'whole_process_cpu_percent_one_core': cpu_ms / (duration * 10),
        'whole_process_private_mib': int(last['private_bytes']) / 1048576,
        'whole_process_private_change_mib': (int(last['private_bytes']) - int(first['private_bytes'])) / 1048576,
        'new_fonts': delta(first, last, 'invalidations'),
        'glyph_build_profile_available': last.get('glyph_build_profile_available') == '1',
        'deferred_ascii_prefill': delta(first, last, 'skipped_ascii_prefill'),
        'translation_cache_hits': delta(first, last, 'translation_cache_hits') if 'translation_cache_hits' in last else None,
        'glyph_cache_hits': delta(first, last, 'glyph_cache_hits') if 'glyph_cache_hits' in last else None,
        'events': events,
        'limitations': [
            '各项为包含子调用的墙钟时间，不能相加或直接视为额外 CPU 开销。',
            '字形统计包含命中和生成，不把所有查找都当成新字形生成。',
            '抽样项仅为估计；首次冷缓存峰值可能没有采到，最大值是截至末行已观察值。',
            '菜单回调间隔不是呈现帧率；本报告不报告 FPS。',
            '进程 CPU/内存包含模拟、渲染等宿主工作，不是插件独占消耗。',
            '采样器存在额外开销；与官方版的差值需要同场景单实例对照。',
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--start', type=float, default=0)
    parser.add_argument('--end', type=float, default=float('inf'))
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    # A live writer may be in the middle of its last row.
    lines = args.capture.read_text(encoding='utf-8').splitlines(keepends=True)
    if lines and not lines[-1].endswith('\n'):
        lines.pop()
    rows = list(csv.DictReader(lines))
    report = summarize(rows, args.start, args.end)
    if args.output:
        args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f"采样时长: {report['duration_seconds']:.1f} 秒; 新字体: {report['new_fonts']}")
    if report['glyph_cache_hits'] is not None:
        print(f"缓存复用：翻译查询 {report['translation_cache_hits']} 次；原生字形查找减少 {report['glyph_cache_hits']} 次")
    for event in sorted(report['events'].values(), key=lambda e: e['estimated_ms_per_second'], reverse=True):
        mode = '抽样估计' if event['sampled'] else '全量计时'
        print(f"{event['label']}: {event['estimated_ms_per_second']:.3f} ms/秒; "
              f"{event['calls_per_second']:.0f} 次/秒; 已观察单次最大 {event['capture_observed_max_ms']:.3f} ms ({mode})")
    print('包含子调用，以上各项不能相加；原生耗时不等于汉化额外开销。')


if __name__ == '__main__':
    main()
