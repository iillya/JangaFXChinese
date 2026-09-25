"""Deterministic clock alignment tests; no window or external collector needed."""
import importlib.util
from pathlib import Path

path = Path(__file__).resolve().parents[1] / 'tools/summarize_slow_frames.py'
spec = importlib.util.spec_from_file_location('slow_frames', path)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

frames = [dict(ProcessID='42', SwapChainAddress='1', CPUStartQPC=str(t), MsCPUBusy='4', MsGPUBusy='NA')
          for t in [0, 16, 32, 82, 98, 114]]
frames += [dict(ProcessID='99', SwapChainAddress='2', CPUStartQPC='0')]
snapshots = [dict(qpc_frequency='1000', snapshot_qpc='0', process_cpu_100ns='0', trace_dropped='3'),
             dict(qpc_frequency='1000', snapshot_qpc='1000', process_cpu_100ns='5000000', trace_dropped='3')]
def span(a, b, event='glyph_new', thread='1', weight='1'):
    return dict(start_qpc=str(a), end_qpc=str(b), event=event, thread=thread, sample_weight=weight, qpc_frequency='1000')
spans = [span(20,50), span(30,45), span(32,35,thread='2'), span(33,34,'lookup',weight='64'),
         span(0,16), span(82,98), span(9,8)]
result = module.analyze(frames, spans, snapshots, 42)
assert result['status'] == 'ok' and result['slow_frame_count'] == 1
frame = result['slow_frames'][0]
assert frame['interval_ms'] == 50 and frame['gpu_busy_ms'] is None
assert frame['events']['glyph_new']['observed_inclusive_ms'] == 21
assert frame['events']['lookup']['observed_inclusive_ms'] == 1
assert frame['events']['lookup']['sampled']
assert frame['process_cpu_percent_one_core_nearby'] == 50
assert result['invalid_spans'] == 1 and result['trace_dropped'] == 3
assert module.analyze([], spans, snapshots, 42)['status'] == 'unavailable'
assert module.analyze(frames, spans, [], 42)['status'] == 'unavailable'
snapshots[-1]['process_cpu_available'] = '0'
assert module.analyze(frames, spans, snapshots, 42)['slow_frames'][0]['process_cpu_percent_one_core_nearby'] is None
assert '不可用' in module.markdown(result)
assert result['glyph_lookup_profile_available'] is None  # Older captures have no availability flag.
snapshots[-1]['glyph_lookup_profile_available'] = '0'
assert module.analyze(frames, spans, snapshots, 42)['glyph_lookup_profile_available'] is False
snapshots[-1]['glyph_lookup_profile_available'] = '1'
assert module.analyze(frames, spans, snapshots, 42)['glyph_lookup_profile_available'] is True
print('PASS: QPC alignment, frame clipping, nested spans, multiple threads, sampled intervals, missing GPU/CPU/frames and dropped data')
