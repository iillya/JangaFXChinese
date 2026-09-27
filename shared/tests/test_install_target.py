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
inspect = support.CheckProductTargetEx
inspect.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.BOOL, wintypes.BOOL, wintypes.LPWSTR, wintypes.UINT]
inspect.restype = wintypes.BOOL
stop = support.StopProductProcesses
stop.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD), wintypes.LPWSTR, wintypes.UINT]
stop.restype = wintypes.BOOL


def stop_targets(directory, product):
    message = ctypes.create_unicode_buffer(1024)
    count = wintypes.DWORD()
    ok = stop(str(directory), product, ctypes.byref(count), message, len(message))
    return bool(ok), count.value, message.value


def suspended(executable):
    return subprocess.Popen([str(executable)], creationflags=0x4 | 0x08000000)



def accepts(directory, product, version=True):
    message = ctypes.create_unicode_buffer(1024)
    return bool(check(str(directory), product, version, message, len(message)))


def progress_channel():
    # A hidden control owned by this test process; no user window is touched.
    user = ctypes.WinDLL('user32', use_last_error=True)
    ctypes.WinDLL('comctl32').InitCommonControls()
    user.CreateWindowExW.argtypes = [wintypes.DWORD, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD,
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.HWND, wintypes.HMENU, wintypes.HINSTANCE, ctypes.c_void_p]
    user.CreateWindowExW.restype = wintypes.HWND
    user.SendMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    user.SendMessageW.restype = wintypes.LPARAM
    user.DestroyWindow.argtypes = [wintypes.HWND]
    user.PeekMessageW.argtypes = [ctypes.POINTER(wintypes.MSG), wintypes.HWND, wintypes.UINT, wintypes.UINT, wintypes.UINT]
    user.DispatchMessageW.argtypes = [ctypes.POINTER(wintypes.MSG)]
    user.DispatchMessageW.restype = wintypes.LPARAM
    create = support.CreateInstallProgress
    create.argtypes = [wintypes.HWND, ctypes.c_int, ctypes.c_int, wintypes.LPWSTR, wintypes.UINT]
    create.restype = wintypes.BOOL
    close = support.CloseInstallProgress
    close.argtypes = [wintypes.HWND]
    close.restype = ctypes.c_int
    report = support.ReportInstallProgress
    report.argtypes = [wintypes.LPCWSTR, ctypes.c_int, ctypes.c_int]
    report.restype = wintypes.BOOL
    window = user.CreateWindowExW(0, 'msctls_progress32', '', 0x80000000, 0, 0, 100, 20, None, None, None, None)
    assert window
    try:
        user.SendMessageW(window, 0x406, 0, 65535)  # PBM_SETRANGE32
        key = ctypes.create_unicode_buffer(128)
        assert not create(window, -1, 65535, key, len(key))
        assert not create(window, 0, 65536, key, len(key))
        assert create(window, 0, 65535, key, len(key))
        assert not report(key.value + 'extra', 1, 2)
        assert not report(key.value, 1, 0)
        assert not report('1:0:0:65535:1', 1, 2)
        assert report(key.value, 1, 2)
        message = wintypes.MSG()
        while user.PeekMessageW(ctypes.byref(message), window, 0, 0, 1):
            user.DispatchMessageW(ctypes.byref(message))
        assert user.SendMessageW(window, 0x408, 0, 0) == 32767
        assert report(key.value, 2, 2)
        while user.PeekMessageW(ctypes.byref(message), window, 0, 0, 1):
            user.DispatchMessageW(ctypes.byref(message))
        assert close(window) == 65534  # 100% belongs to successful child exit.
        assert not report(key.value, 1, 2)  # Completed child's token is invalid.
    finally:
        close(window)
        user.DestroyWindow(window)
    print('PASS: real progress delivery, bounded percentage, invalid channels and token revocation')


def main():
    progress_channel()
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
        # Only our renamed, suspended fixture children are closed in this test.
        outsider = folder / 'other-install'
        outsider.mkdir()
        children = []
        try:
            for product in ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen'):
                host = folder / (product + '.exe')
                shutil.copy2(parent / 'test_startup_support.exe', host)
                children.append(suspended(host))
            launcher = folder / 'ChineseLauncher/GeoGenChineseLauncher.exe'
            launcher.parent.mkdir()
            shutil.copy2(parent / 'test_startup_support.exe', launcher)
            children.append(suspended(launcher))
            external = outsider / 'GeoGen.exe'
            shutil.copy2(parent / 'test_startup_support.exe', external)
            children.append(suspended(external))
            assert not accepts(folder, 'GeoGen')
            message = ctypes.create_unicode_buffer(1024)
            assert inspect(str(folder), 'GeoGen', True, False, message, len(message))
            assert not stop_targets(folder, 'UnknownProduct')[0]
            assert all(c.poll() is None for c in children)
            ok, count, error = stop_targets(folder, 'GeoGen')
            assert ok and count == 2, (ok, count, error)
            assert children[1].wait(timeout=5) != 0 and children[4].wait(timeout=5) != 0
            assert all(children[i].poll() is None for i in (0, 2, 3, 5))
            assert accepts(folder, 'GeoGen')
            assert stop_targets(folder, 'GeoGen')[:2] == (True, 0)
            for product, index in (('EmberGen', 0), ('IlluGen', 2), ('LiquiGen', 3)):
                assert stop_targets(folder, product)[:2] == (True, 1)
                children[index].wait(timeout=5)
            assert children[5].poll() is None  # Same basename in another directory.
        finally:
            for child in children:
                if child.poll() is None: child.terminate()
                child.wait(timeout=5)
    print('PASS: four targets, exact-path forced exit, launcher closure, unrelated-process preservation and default refusal')


if __name__ == '__main__':
    main()
