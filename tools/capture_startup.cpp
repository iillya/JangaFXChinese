// Capture startup text from a new, hidden JangaFX instance without UI input.
// The child is created by this process and terminated after the diagnostic hook
// has had time to write its bounded capture file. No existing host is touched.
#include "../shared/runtime/launcher_support.h"
#include <cstdio>
#include <filesystem>
#include <string>

int wmain(int argc, wchar_t** argv) {
    if (argc < 3 || argc > 5) return 2;
    const bool ember = argc >= 4 && std::wstring(argv[argc - 1]) == L"EmberGen";
    const bool hasProject = argc == 5 || (argc == 4 && !ember);
    if (argc == 5 && !ember) return 2;
    const std::wstring exe = argv[1];
    const std::wstring dll = argv[2];
    if (!std::filesystem::is_regular_file(exe) || !std::filesystem::is_regular_file(dll)) return 3;
    const std::wstring cwd = std::filesystem::path(exe).parent_path().wstring();
    std::wstring command = L"\"" + exe + L"\"";
    if (hasProject) {
        const std::wstring project = argv[3];
        if (!std::filesystem::is_regular_file(project)) return 3;
        command += L" \"" + project + L"\"";
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    if (ember && !SetEnvironmentVariableW(L"EMBERGEN_CHINESE_DIAGNOSTICS", L"1")) return 4;
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, cwd.c_str(),
                        &startup, &process)) return 4;
    auto finish = [&](int code) {
        TerminateProcess(process.hProcess, 0);
        WaitForSingleObject(process.hProcess, 5000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return code;
    };
    wchar_t readyName[96]{}, failedName[96]{};
    if (ember) {
        swprintf_s(readyName, L"Local\\EmberGenChineseHookReady_%lu", process.dwProcessId);
        swprintf_s(failedName, L"Local\\EmberGenChineseHookFailed_%lu", process.dwProcessId);
    } else {
        swprintf_s(readyName, L"Local\\JangaFXChineseHookReady_%lu", process.dwProcessId);
        swprintf_s(failedName, L"Local\\JangaFXChineseHookFailed_%lu", process.dwProcessId);
    }
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, readyName);
    HANDLE failed = CreateEventW(nullptr, TRUE, FALSE, failedName);
    if (!ready || !failed) return finish(5);
    const SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process.hProcess, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    SIZE_T written = 0;
    auto loader = JangaFXLauncher::resolveLoadLibraryEntryPoint(process.dwProcessId);
    HANDLE thread = nullptr;
    if (remote && loader && WriteProcessMemory(process.hProcess, remote, dll.c_str(), bytes, &written) && written == bytes)
        thread = CreateRemoteThread(process.hProcess, nullptr, 0, loader, remote, 0, nullptr);
    if (!thread) {
        CloseHandle(ready); CloseHandle(failed);
        return finish(6);
    }
    const DWORD threadWait = WaitForSingleObject(thread, 20000);
    DWORD loadCode = 0;
    if (threadWait == WAIT_OBJECT_0) GetExitCodeThread(thread, &loadCode);
    HANDLE events[] = {ready, failed};
    const DWORD eventWait = loadCode ? WaitForMultipleObjects(2, events, FALSE, 20000) : WAIT_FAILED;
    CloseHandle(thread); CloseHandle(ready); CloseHandle(failed);
    if (eventWait != WAIT_OBJECT_0) return finish(7);
    ResumeThread(process.hThread);
    const DWORD processWait = WaitForSingleObject(process.hProcess, ember ? 30000 : 12000);
    DWORD exitCode = STILL_ACTIVE;
    GetExitCodeProcess(process.hProcess, &exitCode);
    std::printf("pid=%lu capture=%ls\n", process.dwProcessId,
                (std::filesystem::path(dll).parent_path() / L"captured-ui-text.txt").c_str());
    std::printf("process_wait=%lu exit_code=0x%08lx\n",processWait,exitCode);
    return finish(processWait == WAIT_OBJECT_0 && exitCode != 0 ? 8 : 0);
}
