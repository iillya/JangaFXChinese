"""Audit all installed products independently of their release status.

No translation API, UI automation, or host modification is used. --apply adds
only the explicit human review, preserving every existing dictionary entry.
Raw candidates retain provenance and never become translations by a heuristic.
"""

import argparse
from collections import Counter, defaultdict
import contextlib
import hashlib
import io
import json
from pathlib import Path
from formal_dictionary import save_dictionary
import re
import struct
import sys

from extract_project_strings import EXTENSIONS, strings as project_strings
from reviewed_completion import DIRECTIVE, PRODUCTS
from reviewed_coverage import REVIEWED

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'shared/build/coverage-audit'
FORMAT = re.compile(r'%(?:\d+\$)?[-+#0 ]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|ll|[hlztL])?[diuoxXfFeEgGaAcspqvr%]|\$\([^)]+\)')


def read(path):
    return json.loads(path.read_text(encoding='utf-8'))


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def analysis(product):
    base = ROOT / product / 'build/analysis'
    return base / '1.2.12' if product == 'EmberGen' else base


def dictionaries(product):
    files = list((ROOT / product / 'source/dictionaries').glob('*_zh.json'))
    if product != 'EmberGen':
        files += list((ROOT / 'shared/dictionaries').glob('*_zh.json'))
    result = {}
    for path in sorted(files):
        for key, target in read(path)['translations'].items():
            if not isinstance(target, str) or not target.strip():
                raise ValueError(f'{path}: empty translation {key!r}')
            if key in result and result[key] != target:
                raise ValueError(f'{path}: conflicting translation {key!r}')
            result[key] = target
    return result


def resource_types(executable, host):
    """Check for Win32 menu/dialog/string sources outside the renderer strings."""
    data = executable.read_bytes()
    pe = struct.unpack_from('<I', data, 60)[0]
    optional = pe + 24
    if struct.unpack_from('<H', data, optional)[0] != 0x20b:
        raise ValueError('Expected the reviewed PE32+ host')
    rva = struct.unpack_from('<I', data, optional + 112 + 16)[0]
    if not rva:
        return []
    section = next(s for s in host['sections'] if s['rva'] <= rva < s['rva'] + s['raw_size'])
    root = section['raw'] + rva - section['rva']
    named, numeric = struct.unpack_from('<HH', data, root + 12)
    result = []
    for index in range(named + numeric):
        name = struct.unpack_from('<I', data, root + 16 + index * 8)[0]
        if name & 0x80000000:
            location = root + (name & 0x7fffffff)
            length = struct.unpack_from('<H', data, location)[0]
            name = data[location + 2:location + 2 + length * 2].decode('utf-16-le')
        result.append(name)
    if any(kind in result for kind in (4, 5, 6)):
        raise ValueError(f'{executable}: Win32 menu/dialog/string resources require an additional extractor')
    return result


def refresh():
    sys.path.insert(0, str(ROOT / 'EmberGen/source/tools'))
    from inspect_host import inspect
    from extract_ui_inventory import extract
    from extract_native_cstrings import extract as extract_cstrings
    for product in PRODUCTS:
        folder = analysis(product)
        previous = read(folder / 'host.json')
        with contextlib.redirect_stdout(io.StringIO()):
            host = inspect(folder, Path(previous['host']))
        write(folder / 'odin-strings.json', extract(host))
        extract_cstrings(product)


def collect(product):
    folder = analysis(product)
    host = read(folder / 'host.json')
    executable = Path(host['host'])
    if hashlib.sha256(executable.read_bytes()).hexdigest() != host['sha256']:
        raise ValueError(f'{product}: inventory is for a different executable')
    host['audited_resource_types'] = resource_types(executable, host)
    sources = defaultdict(list)
    for filename, category in [('odin-strings.json', 'native_descriptor'),
                               ('native-cstrings.json', 'native_cstring')]:
        for entry in read(folder / filename):
            evidence = {'kind': category, 'file': executable.name,
                        'rvas': entry.get('rvas', [entry.get('rva')]),
                        'references': entry['references']}
            sources[entry['text']].append(evidence)
            match = DIRECTIVE.match(entry['text'])
            if match:
                sources[match.group(1) or match.group(2)].append({
                    **evidence, 'kind': 'parameter_display_directive',
                    'definition': entry['text']})

    file_inventory = []
    for path in sorted(executable.parent.rglob('*')):
        if not path.is_file():
            continue
        relative = path.relative_to(executable.parent).as_posix()
        if any('chinese' in part.lower() for part in path.relative_to(executable.parent).parts):
            continue  # Never count our own installed package as a UI source.
        ext = path.suffix.lower()
        kind = 'non_text_asset_or_runtime'
        if ext == EXTENSIONS[product]:
            kind = 'project_preset'
        elif ext == '.node_preset':
            kind = 'node_preset'
        elif path.name.endswith('presets.config'):
            kind = 'preset_configuration'
        elif path.name in ('client.wyc', 'config.ini', 'node_menu.config') or path.name.startswith('unins'):
            kind = 'preferences_update_configuration_or_uninstaller_not_ui_catalog'
        elif path.name == 'wyUpdate.exe':
            kind = 'separate_updater_not_hooked'
        elif path.name in ('THIRD_PARTY_LICENSES.txt', 'HDRI.txt'):
            kind = 'third_party_license_notice_not_ui_catalog'
        elif ext in ('.txt', '.json', '.ini', '.config', '.xml', '.html'):
            kind = 'auxiliary_text_resource'
        file_inventory.append({'file': relative, 'size': path.stat().st_size, 'kind': kind})
        if kind not in ('project_preset', 'node_preset', 'preset_configuration'):
            continue
        evidence = {'kind': kind, 'file': relative}
        if kind != 'preset_configuration':
            sources[path.stem].append({**evidence, 'kind': kind + '_name'})
        for value in set(project_strings(path)):
            sources[value].append(evidence)
    return host, sources, file_inventory


def classification(text, evidence, translated, decisions):
    if text in translated:
        return 'translated', 'Exact formal dictionary key'
    if text in decisions:
        return 'context_review', decisions[text]
    if not re.search('[A-Za-z]', FORMAT.sub('', text)):
        return 'excluded', 'Numeric, punctuation, or substitution-only value'
    match = DIRECTIVE.match(text)
    if match:
        return 'excluded', 'Definition wrapper; visible body audited separately'
    if text.startswith(('#', 'json:', 'fmt:', 'http://', 'https://', 'shortcut://')):
        return 'excluded', 'Shader/UI identifier, serialization annotation, or URL'
    if re.search(r'::|(?:^|\n)\s*(?:uniform |#version |#define |#include )|[A-Z]:[/\\].*\.odin', text):
        return 'excluded', 'Code, compiler symbol, or source-code path'
    if re.fullmatch(r'[a-z][a-z0-9_]*(?:[._][a-z0-9_]+)+', text):
        return 'context_review', 'Serialized or parameter identifier; do not infer a visible label'
    if text.startswith(('SSL - ', 'RSA - ', 'ECP - ', 'PK - ', 'PEM - ', 'DHM - ',
                        'X509 - ', 'ASN1 - ', 'AES - ', 'GCM - ', 'BIGNUM - ')):
        return 'excluded', 'Bundled cryptographic library diagnostic'
    if text.startswith(('UI: ', 'JUI: ', 'BVH', 'LBVH', 'PT: ', 'WPT: ', 'GBuffer: ',
                        'StatMC', 'Radix sorter:', 'Terrain: ', '[solver]')):
        return 'excluded', 'Renderer/profiler resource or internal execution label'
    if any(x['kind'] == 'parameter_display_directive' for x in evidence):
        return 'confirmed_missing', 'Explicit visible parameter directive body'
    if any(x['kind'].endswith('_name') for x in evidence):
        return 'confirmed_missing', 'Installed preset filename shown in preset lists'
    # A readable library message or a reflection name is not automatically UI.
    return 'context_review', 'Static candidate; visible use requires call-site or runtime evidence'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--refresh', action='store_true')
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    if args.refresh:
        refresh()
    reuse = read(ROOT / 'tools/coverage_reuse_review.json')
    approved = {**reuse['translations'], **REVIEWED}
    summaries = {}
    unused = set(approved)
    work = []
    for product in PRODUCTS:
        before = dictionaries(product)
        baseline_path = OUT / product / 'baseline.json'
        if not baseline_path.exists():
            write(baseline_path, before)
        baseline = read(baseline_path)
        host, sources, files = collect(product)
        additions = {s: t for s, t in approved.items() if s in sources and s not in before}
        unused -= sources.keys()
        for source, target in additions.items():
            if FORMAT.findall(source) != FORMAT.findall(target):
                raise ValueError(f'Placeholder mismatch: {source!r}')
            if re.findall(r'\$link=[^{]+', source) != re.findall(r'\$link=[^{]+', target):
                raise ValueError(f'Link target changed: {source!r}')
        work.append((product, before, baseline, host, sources, files, additions))
    if unused:
        raise ValueError(f'Reviewed source not observed in any current host: {sorted(unused)}')

    for product, before, baseline, host, sources, files, additions in work:
        translated = dict(before)
        if args.apply:
            target = ROOT / product / 'source/dictionaries/dictionary_zh.json'
            document = read(target) if target.exists() else {
                'id': product.lower() + '-source-coverage-reviewed',
                'language': 'zh-CN', 'translations': {}}
            document['translations'].update(additions)
            document['translations'] = dict(sorted(document['translations'].items()))
            save_dictionary(target, document)
            translated = dictionaries(product)
        for key, value in baseline.items():
            if translated.get(key) != value:
                raise ValueError(f'{product}: previous translation changed: {key!r}')
        records = []
        for source, evidence in sorted(sources.items()):
            status, reason = classification(source, evidence, translated, reuse['deferred'])
            records.append({'text': source, 'status': status, 'reason': reason,
                            'evidence': evidence})
        counts = dict(Counter(x['status'] for x in records))
        summary = {'host_sha256': host['sha256'], 'before': len(baseline),
                   'win32_resource_types': host['audited_resource_types'],
                   'after': len(translated), 'added': len(translated) - len(baseline),
                   'raw_unique_candidates': len(sources), 'classification': counts,
                   'files': dict(Counter(x['kind'] for x in files)),
                   'pending_additions': len(additions) if not args.apply else 0,
                   'limitations': 'Static source audit, not complete runtime UI coverage.'}
        summaries[product] = summary
        product_out = OUT / product
        write(product_out / 'source-inventory.json', records)
        write(product_out / 'resource-files.json', files)
        for status in ('confirmed_missing', 'context_review', 'excluded'):
            write(product_out / (status + '.json'), [x for x in records if x['status'] == status])
        write(product_out / 'added-translations.json', {
            s: t for s, t in translated.items() if s not in baseline})
        print(product, json.dumps(summary, ensure_ascii=False), flush=True)
    write(OUT / 'summary.json', summaries)


if __name__ == '__main__':
    main()
