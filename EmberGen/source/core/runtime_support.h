#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace EmberGenChinese {
struct ScopedFlag {
    bool& value;
    bool previous;
    explicit ScopedFlag(bool& target, bool next = true) : value(target), previous(target) { value = next; }
    ~ScopedFlag() { value = previous; }
    ScopedFlag(const ScopedFlag&) = delete;
    ScopedFlag& operator=(const ScopedFlag&) = delete;
};
inline std::filesystem::path logDirectory() {
    wchar_t path[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path, 32768);
    if (!length || length >= 32768) return {};
    const auto directory = std::filesystem::path(path) / L"EmberGenChinese" / L"logs";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    return error ? std::filesystem::path{} : directory;
}
inline bool environmentEnabled(const wchar_t* name) {
    wchar_t value[8]{};
    return GetEnvironmentVariableW(name, value, 8) == 1 && value[0] == L'1';
}
inline std::filesystem::path processLogPath(const std::filesystem::path& directory, const wchar_t* kind) {
    return directory / (std::wstring(kind) + L"-" + std::to_wstring(GetCurrentProcessId()) + L".txt");
}
// Wake the launcher immediately on every unsuccessful startup path.
struct StartupResult {
    unsigned code = 6;
    bool published = false;
    void publish() noexcept {
        if (published) return;
        published = true;
        try {
            const auto directory = logDirectory();
            if (!directory.empty()) std::ofstream(processLogPath(directory, L"startup"))
                << "pid=" << GetCurrentProcessId() << " code=" << code << '\n';
        } catch (...) {}
        wchar_t name[96]{};
        swprintf_s(name, L"Local\\EmberGenChineseHook%s_%lu", code ? L"Failed" : L"Ready", GetCurrentProcessId());
        HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
        if (event) { SetEvent(event); CloseHandle(event); }
    }
    ~StartupResult() noexcept { publish(); }
};
}
