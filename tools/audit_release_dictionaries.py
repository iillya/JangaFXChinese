"""Check every release dictionary and the staged installer payload.

This audit verifies file inclusion, not whether a text is visible or translated
well in the host. Runtime and visual checks remain separate.
"""

import hashlib
import json
from pathlib import Path
from formal_dictionary import load_dictionary, validate_document


ROOT = Path(__file__).resolve().parents[1]
VERSION = (ROOT / "RELEASE_VERSION").read_text(encoding="ascii").strip()
PRODUCTS = ("EmberGen", "GeoGen", "IlluGen", "LiquiGen")


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate JSON key: {key!r}")
        result[key] = value
    return result


def audit(product: str) -> tuple[int, int, int]:
    source = ROOT / "shared/dictionaries"
    files = sorted(source.glob("*_zh.json"))
    if [path.name for path in files] != ['dictionary_zh.json']:
        raise ValueError('Expected exactly one shared formal dictionary')
    expected = {path.name: path for path in files}
    if len(expected) != len(files):
        raise ValueError(f"{product}: duplicate dictionary filename")
    staged = ROOT / product / "build/out/translations"
    actual = {path.name: path for path in staged.glob("*_zh.json")}
    if set(actual) != set(expected):
        raise ValueError(f"{product}: staged dictionaries differ: "
                         f"missing={sorted(set(expected) - set(actual))}, "
                         f"extra={sorted(set(actual) - set(expected))}")
    for name, source_path in expected.items():
        if digest(source_path) != digest(actual[name]):
            raise ValueError(f"{product}: stale staged dictionary: {name}")
    release = ROOT / product / "dist"
    manifest = json.loads((release / "release-manifest.json").read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    if manifest["version"] != VERSION or Path(manifest["installer"]).name != manifest["installer"]:
        raise ValueError(f"{product}: invalid release version or installer name")
    if digest(release / manifest["installer"]) != manifest["sha256"]:
        raise ValueError(f"{product}: installer hash differs from release manifest")
    packaged = {item["name"].replace("\\", "/").split("/")[-1]: item["sha256"]
                for item in manifest["payload"] if item["name"].replace("\\", "/").startswith("translations/")}
    if set(packaged) != set(expected):
        raise ValueError(f"{product}: installer payload omits dictionaries")
    for name, source_path in expected.items():
        if packaged[name] != digest(source_path):
            raise ValueError(f"{product}: installer contains a stale dictionary: {name}")
    translations = {}
    duplicates = 0
    for path in files:
        document = json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique_object)
        validate_document(document)
        if document.get("language") != "zh-CN" or not isinstance(document.get("translations"), dict):
            raise ValueError(f"{product}: invalid dictionary schema: {path.name}")
        for key, value in load_dictionary(product)["translations"].items():
            if not isinstance(key, str) or not key or not isinstance(value, str) or not value.strip():
                raise ValueError(f"{product}: blank or invalid entry in {path.name}: {key!r}")
            if key in translations:
                duplicates += 1
                if translations[key] != value:
                    raise ValueError(f"{product}: conflicting translation for {key!r}")
            translations[key] = value
    return len(files), len(translations), duplicates


if __name__ == "__main__":
    for name in PRODUCTS:
        count, unique, same = audit(name)
        print(f"{name}: {count} release dictionaries, {unique} translated sources, {same} identical overlaps")
