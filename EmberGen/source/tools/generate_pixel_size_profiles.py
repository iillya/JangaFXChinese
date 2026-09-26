"""Reviewed complete font sizing functions; production uses relocated bodies."""
import hashlib
from analyze_host import Host
from generate_outline_profiles import EXPECTED, ROOT, generate_profiles


def main():
    host = Host(ROOT / "build/analysis/1.2.12")
    if hashlib.sha256(host.data).hexdigest() != EXPECTED:
        raise ValueError("Pixel size profiles require the reviewed EmberGen 1.2.12 host")
    # Request/reset bodies have split MSVC unwind records. Include every chunk.
    generate_profiles(host, (("pixelSize", 0xad7a70, 0xad7cb0),
                             ("nominalRequest", 0xad7270, 0xad7554),
                             ("trueTypeRequest", 0xae84b0, 0xae85d4),
                             ("trueTypeReset", 0xaf4e50, 0xaf501b)),
                      "pixel_size_profiles.h", "generate_pixel_size_profiles.py", direct=("pixelSize",))


if __name__ == "__main__":
    main()
