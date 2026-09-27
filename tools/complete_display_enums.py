"""Publish manually reviewed reflected UI enum display forms for each host.

Only approved groups are considered. Existing entries win. No translation
service, live process modification, or internal identifier replacement occurs.
"""
from collections import defaultdict
from audit_ui_coverage import ROOT, OUT, PRODUCTS, dictionaries, read, write
from extract_enum_arrays import extract
from reviewed_enum_translations import MANUAL, PRESERVE
from formal_dictionary import save_dictionary


def normalize(text):
    return text.replace('_', ' ').casefold()


def forms(name):
    words = name.split('_')
    return sorted({name.replace('_', ' '), ' '.join(w[:1].upper()+w[1:] for w in words)})


def main():
    groups = read(ROOT / 'tools/reviewed_enum_groups.json')
    before = {p: dictionaries(p) for p in PRODUCTS}
    known = defaultdict(set)
    for values in before.values():
        for source, target in values.items():
            known[normalize(source)].add(target)
    summary = {}
    for product in PRODUCTS:
        arrays = extract(product)  # Also validates current executable hash.
        available = {tuple(x['names']): x['rva'] for x in arrays}
        previous = before[product]
        local = defaultdict(set)
        for source, target in previous.items():
            local[normalize(source)].add(target)
        path = ROOT / product / 'source/dictionaries/dictionary_display_enums_zh.json'
        additions, evidence, preserved = {}, [], set()
        for group in groups:
            if product not in group['products']:
                continue
            key = tuple(group['names'])
            if key not in available:
                raise ValueError(f'{product}: reviewed name array no longer present: {key}')
            for name in key:
                if name in PRESERVE:
                    preserved.add(name)
                    continue
                existing = local[normalize(name)]
                if len(existing) == 1:
                    target = next(iter(existing))
                elif name in MANUAL:
                    target = MANUAL[name]
                elif len(known[normalize(name)]) == 1:
                    target = next(iter(known[normalize(name)]))
                else:
                    raise ValueError('Unreviewed translation: '+name)
                for source in forms(name):
                    if source in previous:
                        continue
                    if source in additions and additions[source] != target:
                        raise ValueError('Conflicting display form: '+source)
                    additions[source] = target
                    evidence.append({'display': source, 'translation': target,
                                     'enum_name': name, 'array_rva': available[key],
                                     'validation': 'reviewed reflection group; display spelling inferred from enum formatting'})
        save_dictionary(path, {'translations': additions})
        after = dictionaries(product)
        assert all(after[k] == v for k,v in previous.items()), 'Existing translation changed'
        write(OUT / product / 'enum-additions.json', evidence)
        summary[product] = {'before': len(previous), 'added': len(additions), 'after': len(after),
                            'preserved_algorithm_or_product_names': sorted(preserved)}
        print(product, len(additions), 'new display forms;', len(after), 'total')
    write(OUT / 'enum-completion-summary.json', summary)


if __name__ == '__main__':
    main()
