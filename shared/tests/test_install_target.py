"""Exercise native installer checks in an isolated directory and suspended child."""
import ctypes
from ctypes import wintypes
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
support = ctypes.WinDLL(str(ROOT / 'shared/build/out/support.dll'))
check = support.CheckProductTarget
check.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.BOOL,
                  wintypes.LPWSTR, wintypes.UINT]
check.restype = wintypes.BOOL


def accepts(directory, product, version=True):
    message = ctypes.create_unicode_buffer(1024)
    return bool(check(str(directory), product, version, message, len(message)))


def main():
    parent = ROOT / 'shared/build/tests'
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='install-target-', dir=parent) as temporary:
        folder = Path(temporary)
        assert not accepts(folder, 'UnknownProduct', False)
        for product in ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen'):
            assert not accepts(folder, product)
            assert accepts(folder, product, False)
            # Only the PE headers are read by installation architecture checks.
            stub = bytearray(128)
            stub[:2] = b'MZ'
            struct.pack_into('<I', stub, 0x3c, 64)
            stub[64:68] = b'PE\0\0'
            struct.pack_into('<H', stub, 68, 0x14c)
            host = folder / (product + '.exe')
            host.write_bytes(stub)
            assert not accepts(folder, product)
            struct.pack_into('<H', stub, 68, 0x8664)
            host.write_bytes(stub)
            assert accepts(folder, product)
            host.unlink()
        # This is our own test executable under an isolated GeoGen.exe name.
        # Its main thread remains suspended; no user application is controlled.
        host = folder / 'GeoGen.exe'
        shutil.copy2(parent / 'test_startup_support.exe', host)
        child = subprocess.Popen([str(host)], creationflags=0x4 | 0x08000000)
        try:
            assert not accepts(folder, 'GeoGen')
            assert not accepts(folder, 'GeoGen', False)
        finally:
            child.terminate()
            child.wait(timeout=5)
        assert accepts(folder, 'GeoGen')
    print('PASS: four installer targets, x86 rejection, unsupported product and running-host refusal')


if __name__ == '__main__':
    main()
