#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>
#include "windows_paths.h"

namespace JangaFXLauncher {

inline std::wstring parentDirectory(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : path.substr(0, slash);
}

inline LPTHREAD_START_ROUTINE resolveLoadLibraryEntryPoint(DWORD processId) {
    HMODULE localKernel = GetModuleHandleW(L"kernel32.dll");
    if (!localKernel) return nullptr;
    FARPROC localFunction = GetProcAddress(localKernel, "LoadLibraryW");
    if (!localFunction) return nullptr;

    // LoadLibraryW may be forwarded to KernelBase. Resolve its RVA from the
    // module that owns the function before looking for that module in the child.
    HMODULE owner = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(localFunction), &owner)) return nullptr;
    const auto ownerPath = JangaFXPaths::moduleFilename(owner);
    if (ownerPath.empty()) return nullptr;
    const wchar_t* ownerName = wcsrchr(ownerPath.c_str(), L'\\');
    ownerName = ownerName ? ownerName + 1 : ownerPath.c_str();
    const uintptr_t functionRva = reinterpret_cast<uintptr_t>(localFunction) -
                                  reinterpret_cast<uintptr_t>(owner);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId);
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W module{};
        module.dwSize = sizeof(module);
        if (Module32FirstW(snapshot, &module)) {
            do {
                if (_wcsicmp(module.szModule, ownerName) == 0 && functionRva < module.modBaseSize) {
                    CloseHandle(snapshot);
                    return reinterpret_cast<LPTHREAD_START_ROUTINE>(
                        reinterpret_cast<uintptr_t>(module.modBaseAddr) + functionRva);
                }
            } while (Module32NextW(snapshot, &module));
        }
        CloseHandle(snapshot);
    }

    // A fresh suspended child can reject module snapshots. Windows KnownDLL
    // mappings share an address within one boot; only use that fallback for the
    // two system modules that can own LoadLibraryW.
    return _wcsicmp(ownerName, L"kernel32.dll") == 0 ||
           _wcsicmp(ownerName, L"KernelBase.dll") == 0
        ? reinterpret_cast<LPTHREAD_START_ROUTINE>(localFunction) : nullptr;
}

inline std::wstring executablePath() {
    return JangaFXPaths::moduleFilename(nullptr);
}

inline bool isRegularFile(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::wstring findProductRoot(const std::wstring& startDirectory,
                                    const std::wstring& product) {
    std::wstring directory = startDirectory;
    for (int depth = 0; depth < 10; ++depth) {
        if (isRegularFile(directory + L"\\" + product + L".exe")) return directory;
        const std::wstring parent = parentDirectory(directory);
        if (parent.empty() || parent == directory) break;
        directory = parent;
    }
    const std::wstring installed = L"C:\\Program Files\\JangaFX\\" + product;
    return isRegularFile(installed + L"\\" + product + L".exe") ? installed : L"";
}

} // namespace JangaFXLauncher
