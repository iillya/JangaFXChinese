"""Extract tagged UTF-8 strings from installed JangaFX project presets.

This is read-only and does not classify every serialized property as UI. Review
the results against rendered text before adding strings to a display dictionary.
"""

import json
import struct
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INSTALL = Path("C:/Program Files/JangaFX")
EXTENSIONS = {
    "EmberGen": ".ember",
    "GeoGen": ".geogen",
    "IlluGen": ".illugen",
    "LiquiGen": ".liquigen",
}


def strings(path: Path):
    data = path.read_bytes()
    # The project's tagged string value is 0x0e, uint32 length, UTF-8 bytes.
    for offset in range(len(data) - 5):
        if data[offset] != 0x0E:
            continue
        length = struct.unpack_from("<I", data, offset + 1)[0]
        if not 2 <= length <= 12000 or offset + 5 + length > len(data):
            continue
        try:
            value = data[offset + 5:offset + 5 + length].decode("utf-8")
        except UnicodeDecodeError:
            continue
        if all(char.isprintable() or char in "\n\r\t" for char in value):
            yield value


def main():
    for product, extension in EXTENSIONS.items():
        source = INSTALL / product
        files = sorted(path for path in source.rglob("*" + extension)
                       if "ChineseLauncher" not in path.parts)
        found = defaultdict(set)
        for path in files:
            for value in strings(path):
                found[value].add(str(path.relative_to(source)).replace("\\", "/"))
        destination = ROOT / product / "build" / "analysis" / "project-strings.json"
        destination.parent.mkdir(parents=True, exist_ok=True)
        payload = {
            "source": str(source),
            "files_scanned": len(files),
            "strings": [{"text": text, "files": sorted(paths)}
                        for text, paths in sorted(found.items())],
        }
        destination.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(product, len(files), "projects,", len(found), "distinct strings")


if __name__ == "__main__":
    main()
