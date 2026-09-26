#include "../runtime/launcher_support.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

int wmain(int argc, wchar_t** argv) {
    if (argc != 3 && argc != 4) return 2;
    const std::wstring exe = argv[1], dll = argv[2];
    const std::wstring cwd = exe.substr(0, exe.find_last_of(L"\\/"));
    std::wstring command = L"\"" + exe + L"\"";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, cwd.c_str(), &startup, &process)) {
        std::printf("create failed %lu\n", GetLastError()); return 3;
    }
    wchar_t readyName[96]{}, failedName[96]{};
    swprintf_s(readyName, L"Local\\JangaFXChineseHookReady_%lu", process.dwProcessId);
    swprintf_s(failedName, L"Local\\JangaFXChineseHookFailed_%lu", process.dwProcessId);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, readyName);
    HANDLE failed = CreateEventW(nullptr, TRUE, FALSE, failedName);
    const SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process.hProcess, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    SIZE_T written = 0;
    HANDLE thread = nullptr;
    const auto loader = JangaFXLauncher::resolveLoadLibraryEntryPoint(process.dwProcessId);
    if (ready && failed && remote && loader &&
        WriteProcessMemory(process.hProcess, remote, dll.c_str(), bytes, &written) && written == bytes)
        thread = CreateRemoteThread(process.hProcess, nullptr, 0, loader, remote, 0, nullptr);
    DWORD threadWait = thread ? WaitForSingleObject(thread, 20000) : WAIT_FAILED;
    DWORD loadCode = 0, eventWait = WAIT_FAILED;
    if (threadWait == WAIT_OBJECT_0) {
        GetExitCodeThread(thread, &loadCode);
        HANDLE events[] = {ready, failed};
        if (loadCode) eventWait = WaitForMultipleObjects(2, events, FALSE, 20000);
    }
    std::printf("pid=%lu thread=0x%08lX load=0x%08lX event=0x%08lX\n",
                process.dwProcessId, threadWait, loadCode, eventWait);
    TerminateProcess(process.hProcess, 0);
    WaitForSingleObject(process.hProcess, 5000);
    if (eventWait == WAIT_OBJECT_0) {
        wchar_t localAppData[32768]{};
        assert(GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, 32768) > 0);
        const auto product = std::filesystem::path(exe).stem().wstring();
        const auto report = std::filesystem::path(localAppData) / L"JangaFXChinese" / product /
            L"logs" / (L"compatibility-" + std::to_wstring(process.dwProcessId) + L".txt");
        std::ifstream file(report);
        const std::string summary((std::istreambuf_iterator<char>(file)), {});
        for (const char* expected : {"ready=1", "valid_image=1", "text_matches=1",
                                     "font_records=13", "fonts_patched=1",
                                     "translations_loaded=1",
                                     "detour_status=0", "module_pinned=1",
                                     "wrap_hook=1", "text_widget_hook=1", "menu_hook=1", "font_restore=-1",
                                     "font_hooks=1", "share_fonts=1", "lazy_ascii=1", "glyph_cache=1",
                                     "reuse_outlines=1", "reuse_pixel_size=1", "fuzzy_enabled=1"})
            assert(summary.find(expected) != std::string::npos);
        const auto rejected = argc == 4 ? std::stoi(argv[3]) : 0;
        assert(summary.find("dictionaries_rejected=" + std::to_string(rejected)) != std::string::npos);
    }
    if (thread) CloseHandle(thread);
    if (ready) CloseHandle(ready);
    if (failed) CloseHandle(failed);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return eventWait == WAIT_OBJECT_0 ? 0 : 1;
}
