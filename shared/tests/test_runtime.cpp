#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <string>
#include <vector>

using RemoteEntry = LPTHREAD_START_ROUTINE;
RemoteEntry remoteLoadLibrary(DWORD pid) {
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    FARPROC function = GetProcAddress(kernel, "LoadLibraryW");
    HMODULE owner = nullptr;
    if (!function || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(function), &owner)) return nullptr;
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(owner, path, MAX_PATH);
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    const uintptr_t rva = reinterpret_cast<uintptr_t>(function) - reinterpret_cast<uintptr_t>(owner);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W module{};
        module.dwSize = sizeof(module);
        if (Module32FirstW(snapshot, &module)) do {
            if (_wcsicmp(module.szModule, name) == 0 && rva < module.modBaseSize) {
                const auto result = reinterpret_cast<RemoteEntry>(reinterpret_cast<uintptr_t>(module.modBaseAddr) + rva);
                CloseHandle(snapshot);
                return result;
            }
        } while (Module32NextW(snapshot, &module));
        CloseHandle(snapshot);
    }
    return reinterpret_cast<RemoteEntry>(function);
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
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
    const auto loader = remoteLoadLibrary(process.dwProcessId);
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
    if (thread) CloseHandle(thread);
    if (ready) CloseHandle(ready);
    if (failed) CloseHandle(failed);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return eventWait == WAIT_OBJECT_0 ? 0 : 1;
}
