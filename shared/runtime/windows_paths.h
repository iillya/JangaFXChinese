#pragma once
#include <windows.h>
#include <string>

namespace JangaFXPaths {
// Keep large Windows path buffers off the worker thread's stack. These helpers
// are used only during startup; rendering performs no environment/path reads.
inline std::wstring moduleFilename(HMODULE module) {
    std::wstring buffer(1024, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (!length) return {};
        if (length < buffer.size()) { buffer.resize(length); return buffer; }
        if (buffer.size() == 32768) return {};
        buffer.resize((buffer.size() * 2 < 32768) ? buffer.size() * 2 : 32768);
    }
}
inline std::wstring environment(const wchar_t* name) {
    const DWORD required = GetEnvironmentVariableW(name, nullptr, 0);
    if (!required || required > 32768) return {};
    std::wstring buffer(required, L'\0');
    const DWORD length = GetEnvironmentVariableW(name, buffer.data(), required);
    if (!length || length >= required) return {};
    buffer.resize(length);
    return buffer;
}
inline std::wstring windowsDirectory() {
    std::wstring buffer(32768, L'\0');
    const UINT length = GetWindowsDirectoryW(buffer.data(), static_cast<UINT>(buffer.size()));
    if (!length || length >= buffer.size()) return {};
    buffer.resize(length);
    return buffer;
}
} // namespace JangaFXPaths
