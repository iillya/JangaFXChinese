#pragma once
#ifdef EMBERGEN_PROFILE_BUILD
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace EmberGenFrameCapture {
inline bool start(const std::wstring& folder, DWORD processId, unsigned seconds = 300) noexcept {
    try {
        wchar_t local[32768]{};
        const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);
        if (!length || length >= 32768) return false;
        const auto logs = std::filesystem::path(local) / L"EmberGenChinese/logs";
        std::error_code error; std::filesystem::create_directories(logs, error);
        if (error) return false;
        const auto id = std::to_wstring(processId);
        std::ofstream status(logs / (L"frame-capture-" + id + L".txt"));
        const auto exe = std::filesystem::path(folder) / L"PresentMon.exe";
        if (!std::filesystem::is_regular_file(exe)) { status << "unavailable: PresentMon.exe missing\n"; return false; }
        const auto output = logs / (L"presents-" + id + L".csv");
        LARGE_INTEGER nonce{}; QueryPerformanceCounter(&nonce);
        // Explicit PID targets only our child; no hotkey, elevation, existing
        // session termination or visible console is involved.
        std::wstring command = L"\"" + exe.wstring() + L"\" --process_id " + id +
            L" --output_file \"" + output.wstring() + L"\" --session_name EmberGenChinese_" + id +
            L"_" + std::to_wstring(nonce.QuadPart) + L" --qpc_time --timed " + std::to_wstring(seconds) +
            L" --terminate_after_timed --terminate_on_proc_exit --no_console_stats --no_track_input";
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        const auto diagnostic = logs / (L"presentmon-" + id + L".log");
        HANDLE log = CreateFileW(diagnostic.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &attributes, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   &attributes, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (log == INVALID_HANDLE_VALUE || input == INVALID_HANDLE_VALUE) {
            if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
            if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
            status << "unavailable: diagnostic handles\n"; return false;
        }
        STARTUPINFOW startup{}; startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = log; startup.hStdError = log; startup.hStdInput = input;
        PROCESS_INFORMATION child{};
        const bool created = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW, nullptr, folder.c_str(), &startup, &child) != FALSE;
        const DWORD failure = created ? ERROR_SUCCESS : GetLastError();
        CloseHandle(log); CloseHandle(input);
        if (created) { CloseHandle(child.hThread); CloseHandle(child.hProcess); }
        status << "collector_started=" << created << " win32_error=" << failure << '\n'
               << "A started collector is not proof of valid frames; inspect CSV and collector log.\n";
        return created;
    } catch (...) { return false; }
}
}
#endif
