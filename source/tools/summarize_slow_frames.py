"""Join PresentMon application-frame intervals to timestamped localization spans.

No UI control. Missing ETW/GPU data stays unavailable; sampled spans are not
proof that a frame contained no localization work. Inclusive categories overlap.
"""
import argparse
import bisect
import csv
import json
import math
import os
import re
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median


def read_csv(path):
    if not path.is_file():
        return []
    lines = path.read_text(encoding='utf-8-sig').splitlines(keepends=True)
    if lines and not lines[-1].endswith('\n'):
        lines.pop()
    return list(csv.DictReader(lines))


def stream_spans(path):
    if not path.is_file():
        return
    with path.open(encoding='utf-8-sig', newline='') as stream:
        def complete_lines():
            for line in stream:
                if not line.endswith('\n'):
                    return
                yield line
        yield from csv.DictReader(complete_lines())


def number(value):
    try:
        result = float(value)
        return result if math.isfinite(result) else None
    except (TypeError, ValueError):
        return None


def union_ticks(intervals):
    total = 0
    end = None
    for a, b in sorted(intervals):
        if end is None or a >= end:
            total += b - a
        elif b > end:
            total += b - end
        end = b if end is None else max(end, b)
    return total


def analyze(presents, spans, snapshots, pid):
    result = {'pid': pid, 'status': 'unavailable', 'slow_frames': [], 'limitations': [
        '帧区间来自 PresentMon 的 CPUStartQPC 至下一帧 CPUStartQPC，不使用菜单回调冒充帧率。',
        '慢帧候选可能包含启动、空闲、失焦或帧率限制；不自动等同于可感知卡顿。',
        '查询/转换/普通字形为 1/64 抽样；生成与排版全量计时。未观测到耗时不证明没有开销。',
        '分项包含原生调用且彼此嵌套，不能相加作为插件独占 CPU 时间。',
        '进程 CPU 是附近采样区间的整进程负载；PresentMon CPU busy 不是整机 CPU 百分比。',
        'GPU 时间来自 ETW，缺失时为 null；不是整张显卡利用率。',
        '诊断本身有开销；不能用本报告直接推算正式版相对官方版的 FPS 损失。',
    ]}
    if not snapshots:
        result['reason'] = '缺少插件时钟/采样数据'; return result
    for flag in ('trace_available', 'glyph_build_profile_available', 'glyph_lookup_profile_available'):
        value = snapshots[-1].get(flag)
        result[flag] = None if value not in ('0', '1') else value == '1'
    frequency = number(snapshots[-1].get('qpc_frequency'))
    if not frequency or frequency <= 0:
        result['reason'] = '缺少有效 QPC 频率'; return result
    frames = [r for r in presents if str(r.get('ProcessID')) == str(pid) and number(r.get('CPUStartQPC')) is not None]
    if len(frames) < 2:
        result['reason'] = '未取得本进程至少两帧有效呈现数据；请检查 presentmon 日志'; return result
    chains = Counter(r.get('SwapChainAddress', '') for r in frames)
    chain = chains.most_common(1)[0][0]
    frames = sorted((r for r in frames if r.get('SwapChainAddress', '') == chain), key=lambda r: int(r['CPUStartQPC']))
    times = [int(r['CPUStartQPC']) for r in frames]
    history = []
    slow = []
    for index, (start, end) in enumerate(zip(times, times[1:])):
        if end <= start:
            continue
        duration = (end - start) * 1000 / frequency
        threshold = max(33.333, 2 * median(history[-60:])) if history else 33.333
        history.append(duration)
        if duration <= threshold:
            continue
        row = frames[index]
        def metric(*names):
            for name in names:
                value = number(row.get(name))
                if value is not None:
                    return value
            return None
        slow.append({'frame_index': index, 'start_qpc': start, 'end_qpc': end,
                     'interval_ms': duration, 'threshold_ms': threshold,
                     'cpu_busy_ms': metric('MsCPUBusy', 'CPUBusy'),
                     'cpu_wait_ms': metric('MsCPUWait', 'CPUWait'),
                     'gpu_busy_ms': metric('MsGPUBusy', 'GPUBusy'),
                     'gpu_time_ms': metric('MsGPUTime', 'GPUTime'),
                     'runtime': row.get('PresentRuntime'), 'present_mode': row.get('PresentMode'),
                     'events': {}, 'process_cpu_percent_one_core_nearby': None})
    starts = [f['start_qpc'] for f in slow]
    ends = [f['end_qpc'] for f in slow]
    buckets = [defaultdict(list) for _ in slow]
    invalid_spans = 0
    span_count = 0
    for row in spans:
        span_count += 1
        try:
            a, b = int(row['start_qpc']), int(row['end_qpc'])
            weight = int(row['sample_weight'])
            if b < a or weight not in (1, 64) or int(row['qpc_frequency']) != int(frequency):
                raise ValueError()
        except (KeyError, TypeError, ValueError):
            invalid_spans += 1; continue
        lo = bisect.bisect_right(ends, a)
        hi = bisect.bisect_left(starts, b)
        for index in range(lo, hi):
            buckets[index][(row['event'], row['thread'], weight)].append((max(a, starts[index]), min(b, ends[index])))
    for frame, bucket in zip(slow, buckets):
        for (event, _, weight), intervals in bucket.items():
            observed = union_ticks(intervals) * 1000 / frequency
            item = frame['events'].setdefault(event, {'observed_inclusive_ms': 0, 'sample_weight': weight})
            item['observed_inclusive_ms'] += observed
        # Do not multiply sparse per-frame samples into false precise totals.
        for item in frame['events'].values():
            item['sampled'] = item['sample_weight'] != 1
    snapshots = sorted((s for s in snapshots if number(s.get('snapshot_qpc')) is not None), key=lambda s: int(s['snapshot_qpc']))
    stamp = [int(s['snapshot_qpc']) for s in snapshots]
    for frame in slow:
        mid = (frame['start_qpc'] + frame['end_qpc']) // 2
        pos = bisect.bisect_right(stamp, mid)
        if 0 < pos < len(stamp):
            a, b = snapshots[pos - 1], snapshots[pos]
            seconds = (stamp[pos] - stamp[pos - 1]) / frequency
            cpu_a, cpu_b = number(a.get('process_cpu_100ns')), number(b.get('process_cpu_100ns'))
            if 0 < seconds <= 2 and cpu_a is not None and cpu_b is not None and cpu_b >= cpu_a:
                if a.get('process_cpu_available') != '0' and b.get('process_cpu_available') != '0':
                    frame['process_cpu_percent_one_core_nearby'] = (cpu_b - cpu_a) / 1e7 / seconds * 100
    result.update(status='ok', swap_chain=chain, frame_rows=len(frames),
                  duration_seconds=(times[-1] - times[0]) / frequency,
                  median_interval_ms=median(history) if history else None,
                  slow_frame_count=len(slow), slow_frames=slow, invalid_spans=invalid_spans,
                  trace_dropped=max((int(s.get('trace_dropped') or 0) for s in snapshots), default=0),
                  trace_budget_dropped=max((int(s.get('trace_budget_dropped') or 0) for s in snapshots), default=0),
                  span_rows=span_count, gpu_metric_available=any(number(r.get('MsGPUBusy', r.get('GPUBusy'))) is not None for r in frames))
    return result


def markdown(result):
    lines = ['# 自动慢帧诊断', '', f"进程：{result['pid']}；状态：{result['status']}", '']
    if result['status'] != 'ok':
        lines += [result['reason'], '', '没有有效呈现数据时，不用菜单频率或 CPU 占用替代帧率。']
    else:
        lines += [f"有效呈现记录 {result['frame_rows']} 条；慢帧候选 {result['slow_frame_count']} 个；丢弃跨度 {result['trace_dropped']}，超预算 {result['trace_budget_dropped']}。", '',
                  '| 帧序号 | 区间 ms | CPU busy ms | GPU busy ms | 观测到的新字形生成 ms |',
                  '| --- | ---: | ---: | ---: | ---: |']
        value = lambda v: '不可用' if v is None else f'{v:.3f}'
        for frame in sorted(result['slow_frames'], key=lambda f: f['interval_ms'], reverse=True)[:20]:
            glyph = frame['events'].get('glyph_new', {}).get('observed_inclusive_ms')
            lines.append(f"| {frame['frame_index']} | {frame['interval_ms']:.3f} | {value(frame['cpu_busy_ms'])} | {value(frame['gpu_busy_ms'])} | {value(glyph)} |")
    lines += ['', '## 解读限制', ''] + ['- ' + s for s in result['limitations']]
    if result.get('collector_warnings'):
        lines += ['', '## 采集器警告', ''] + ['- ' + s for s in result['collector_warnings']]
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--logs', type=Path, default=Path(os.environ.get('LOCALAPPDATA', '.')) / 'EmberGenChinese/logs')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    result = analyze(read_csv(args.logs / f'presents-{args.pid}.csv'), stream_spans(args.logs / f'spans-{args.pid}.csv'),
                     read_csv(args.logs / f'performance-{args.pid}.csv'), args.pid)
    diagnostic = args.logs / f'presentmon-{args.pid}.log'
    log = diagnostic.read_text(encoding='utf-8', errors='replace') if diagnostic.is_file() else ''
    result['collector_warnings'] = [line.strip() for line in log.splitlines() if re.search(r'warning:|error:', line, re.I)]
    result['etw_lost_events_reported'] = sum(map(int, re.findall(r'(\d+) ETW events were lost', log)))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    args.output.with_suffix('.md').write_text(markdown(result), encoding='utf-8')
    print(f"status={result['status']} slow_frames={len(result['slow_frames'])}")


if __name__ == '__main__':
    main()
