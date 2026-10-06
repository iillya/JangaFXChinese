"""Maintain the single shared dictionary and its product overrides."""
import json
import ctypes
from ctypes import wintypes
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import tempfile
import time
ROOT = Path(__file__).resolve().parents[1]
PRODUCTS = ('EmberGen', 'GeoGen', 'IlluGen', 'LiquiGen')


def dictionary_path():
    return ROOT / 'shared/dictionaries/dictionary_zh.json'


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate dictionary key: {key!r}')
        result[key] = value
    return result


def validate_document(document):
    if document.get('language') != 'zh-CN' or document.get('schema_version', 1) not in (1, 2):
        raise ValueError('Unsupported formal dictionary language or schema')
    scopes = document.get('products', {})
    if not isinstance(scopes, dict) or set(scopes) - set(PRODUCTS):
        raise ValueError('Invalid formal dictionary product scopes')
    for scope in (document, *scopes.values()):
        if not isinstance(scope, dict):
            raise ValueError('Invalid dictionary scope')
        for kind in ('translations', 'templates'):
            entries = scope.get(kind, {})
            if not isinstance(entries, dict):
                raise ValueError('Invalid dictionary entries')
            for key, value in entries.items():
                if not isinstance(key, str) or not key or not isinstance(value, str) or not value.strip():
                    raise ValueError(f'Invalid reviewed dictionary entry: {key!r}')


@contextmanager
def dictionary_lock(target):
    # Windows releases this mutex even if a review process crashes. No stale
    # lock files remain in the source tree, and concurrent batches cannot lose
    # one another's additions between read and atomic replacement.
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateMutexW.argtypes = [ctypes.c_void_p, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.CreateMutexW.restype = wintypes.HANDLE
    kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel.WaitForSingleObject.restype = wintypes.DWORD
    kernel.ReleaseMutex.argtypes = [wintypes.HANDLE]
    kernel.ReleaseMutex.restype = wintypes.BOOL
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.CloseHandle.restype = wintypes.BOOL
    identity = hashlib.sha256(str(target.resolve()).casefold().encode('utf-8')).hexdigest()
    handle = kernel.CreateMutexW(None, False, 'Local\\JangaFXDictionary_' + identity)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    acquired = False
    try:
        status = kernel.WaitForSingleObject(handle, 30000)
        if status not in (0, 0x80):
            raise TimeoutError('Unable to acquire formal dictionary write lock')
        acquired = True
        yield
    finally:
        if acquired:
            kernel.ReleaseMutex(handle)
        kernel.CloseHandle(handle)


def resolve(document, product):
    if product not in PRODUCTS:
        raise ValueError('Unknown product')
    result = {kind: dict(document.get(kind, {})) for kind in ('translations', 'templates')}
    scope = document.get('products', {}).get(product, {})
    for key, value in scope.get('translations', {}).items():
        if value:
            result['translations'][key] = value
            result['templates'].pop(key, None)
    for key, value in scope.get('templates', {}).items():
        if value:
            result['templates'][key] = value
    return result


def load_dictionary(product):
    document = json.loads(dictionary_path().read_text(encoding='utf-8-sig'), object_pairs_hook=unique)
    validate_document(document)
    return resolve(document, product)


def save_dictionary(requested_path, additions):
    # Former product paths remain supported by review tools, but are not written.
    relative = Path(requested_path).resolve().relative_to(ROOT.resolve())
    if relative.parts[:2] == ('shared', 'dictionaries'):
        products = PRODUCTS
    elif len(relative.parts) >= 4 and relative.parts[0] in PRODUCTS and relative.parts[1:3] == ('source', 'dictionaries'):
        products = (relative.parts[0],)
    else:
        raise ValueError('Unknown formal dictionary destination')
    target = dictionary_path()
    with dictionary_lock(target):
        _save_dictionary(target, products, additions)


def _save_dictionary(target, products, additions):
    document = json.loads(target.read_text(encoding='utf-8-sig'), object_pairs_hook=unique)
    validate_document(document)
    resolved = {p: resolve(document, p) for p in products}
    for kind in ('translations', 'templates'):
        for key, value in additions.get(kind, {}).items():
            if not isinstance(key, str) or not key or not isinstance(value, str) or not value.strip():
                raise ValueError('Invalid reviewed dictionary entry')
            for product in products:
                previous = resolved[product][kind].get(key)
                if previous is not None and previous != value:
                    raise ValueError(f'{product}: conflicting reviewed translation: {key!r}')
            document.setdefault(kind, {}).setdefault(key, value)
        if kind in document:
            document[kind] = dict(sorted(document[kind].items()))
    validate_document(document)
    content = (json.dumps(document, ensure_ascii=False, indent=2)+'\n').encode('utf-8')
    if target.read_bytes() == content:
        return
    with tempfile.NamedTemporaryFile(dir=target.parent, prefix='.dictionary-', suffix='.tmp', delete=False) as stream:
        temporary = Path(stream.name)
        try:
            stream.write(content)
            stream.flush()
            os.fsync(stream.fileno())
        except BaseException:
            stream.close()
            temporary.unlink(missing_ok=True)
            raise
    try:
        # A newly written file can briefly be held by a Windows scanner even
        # while our named mutex excludes other dictionary writers. Retry only
        # transient sharing/access failures, keeping the mutex held throughout.
        for attempt in range(6):
            try:
                temporary.replace(target)
                break
            except OSError as error:
                if getattr(error, 'winerror', None) not in (5, 32) or attempt == 5:
                    raise
                time.sleep(0.01 * (2 ** attempt))
    finally:
        temporary.unlink(missing_ok=True)
