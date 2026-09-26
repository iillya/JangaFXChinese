"""Route reviewed additions into the one formal dictionary for each product."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen')


def save_dictionary(requested_path, additions):
    requested = Path(requested_path).resolve()
    relative = requested.relative_to(ROOT)
    if relative.parts[:2] == ('shared', 'dictionaries'):
        products = PRODUCTS[1:]
    elif relative.parts[0] in PRODUCTS and relative.parts[1:3] == ('source', 'dictionaries'):
        products = (relative.parts[0],)
    else:
        raise ValueError('Formal dictionary writes must target a known product')
    plans = []
    for product in products:
        target = ROOT / product / 'source/dictionaries/dictionary_zh.json'
        document = json.loads(target.read_text(encoding='utf-8'))
        for kind in ('translations', 'templates'):
            for key, value in additions.get(kind, {}).items():
                if not isinstance(key, str) or not key or not isinstance(value, str) or not value.strip():
                    raise ValueError('Invalid reviewed dictionary entry')
                entries = document.setdefault(kind, {})
                if key in entries and entries[key] != value:
                    raise ValueError(f'{product}: conflicting reviewed translation: {key!r}')
                entries[key] = value
            if kind in document:
                document[kind] = dict(sorted(document[kind].items()))
        plans.append((target, document))
    # Validate all products before committing common additions to any one.
    for target, document in plans:
        temporary = target.with_suffix('.json.tmp')
        temporary.write_text(json.dumps(document, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
        temporary.replace(target)
