"""Extract the complete ICO group from the installed JangaFX executables.

ExtractAssociatedIcon only returns one small image. The Windows resource APIs
provide every size in the host's RT_GROUP_ICON without modifying the host.
"""
import ctypes
from ctypes import wintypes
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
KERNEL = ctypes.WinDLL('kernel32', use_last_error=True)
HANDLE = ctypes.c_void_p
RESOURCE = ctypes.c_void_p
ENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, HANDLE, RESOURCE, RESOURCE, ctypes.c_ssize_t)

KERNEL.LoadLibraryExW.argtypes = [wintypes.LPCWSTR, HANDLE, wintypes.DWORD]
KERNEL.LoadLibraryExW.restype = HANDLE
KERNEL.FreeLibrary.argtypes = [HANDLE]
KERNEL.EnumResourceNamesW.argtypes = [HANDLE, RESOURCE, ENUMPROC, ctypes.c_ssize_t]
KERNEL.FindResourceW.argtypes = [HANDLE, RESOURCE, RESOURCE]
KERNEL.FindResourceW.restype = HANDLE
KERNEL.LoadResource.argtypes = [HANDLE, HANDLE]
KERNEL.LoadResource.restype = HANDLE
KERNEL.LockResource.argtypes = [HANDLE]
KERNEL.LockResource.restype = HANDLE
KERNEL.SizeofResource.argtypes = [HANDLE, HANDLE]
KERNEL.SizeofResource.restype = wintypes.DWORD


def resource_bytes(module, name, kind):
    found = KERNEL.FindResourceW(module, RESOURCE(name), RESOURCE(kind))
    if not found:
        raise OSError('Missing resource')
    size = KERNEL.SizeofResource(module, found)
    address = KERNEL.LockResource(KERNEL.LoadResource(module, found))
    if not address or not size:
        raise OSError('Empty resource')
    return ctypes.string_at(address, size)


def complete_icon(executable):
    module = KERNEL.LoadLibraryExW(str(executable), None, 0x2)
    if not module:
        raise OSError(ctypes.get_last_error())
    try:
        names = []

        @ENUMPROC
        def receive(_module, _kind, name, _context):
            names.append(name)
            return True

        KERNEL.EnumResourceNamesW(module, RESOURCE(14), receive, 0)
        if not names:
            raise ValueError('No RT_GROUP_ICON')
        groups = []
        for name in names:
            raw = resource_bytes(module, name, 14)
            if len(raw) < 6:
                continue
            reserved, kind, count = struct.unpack_from('<HHH', raw)
            if reserved or kind != 1 or len(raw) < 6 + 14 * count:
                continue
            groups.append((count, raw))
        if not groups:
            raise ValueError('Invalid RT_GROUP_ICON')
        count, group = max(groups, key=lambda item: item[0])
        images = []
        for index in range(count):
            width, height, colors, reserved, planes, bits, size, image_id = struct.unpack_from(
                '<BBBBHHIH', group, 6 + index * 14)
            image = resource_bytes(module, image_id, 3)
            if len(image) != size:
                raise ValueError('Icon image size mismatch')
            images.append((width, height, colors, reserved, planes, bits, image))
        offset = 6 + len(images) * 16
        directory = bytearray(struct.pack('<HHH', 0, 1, len(images)))
        for width, height, colors, reserved, planes, bits, image in images:
            directory += struct.pack('<BBBBHHII', width, height, colors, reserved,
                                     planes, bits, len(image), offset)
            offset += len(image)
        for *_metadata, image in images:
            directory += image
        return bytes(directory), len(images)
    finally:
        KERNEL.FreeLibrary(module)


def main():
    for product in ('GeoGen', 'IlluGen', 'LiquiGen'):
        host = Path('C:/Program Files/JangaFX') / product / (product + '.exe')
        data, count = complete_icon(host)
        target = ROOT / product / 'source/installer' / (product + '.ico')
        target.write_bytes(data)
        print(product, count, 'sizes,', len(data), 'bytes:', target)


if __name__ == '__main__':
    main()
