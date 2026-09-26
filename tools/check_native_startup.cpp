// Observe only a child created here, without injection or UI input. Stop before
// a fatal error dialog; records the original host's first/second-chance AV RVA.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <string>

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    const std::wstring exe = argv[1];
    std::wstring command = L"\"" + exe + L"\"";
    const auto folder = std::filesystem::path(exe).parent_path().wstring();
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup); startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
        DEBUG_ONLY_THIS_PROCESS | CREATE_NO_WINDOW, nullptr, folder.c_str(), &startup, &process)) return 3;
    uintptr_t image = 0;
    bool alive = true, failed = false;
    const auto begin = GetTickCount64();
    while (alive && GetTickCount64() - begin < 12000) {
        DEBUG_EVENT event{};
        if (!WaitForDebugEvent(&event, 100)) continue;
        DWORD disposition = DBG_CONTINUE;
        if (event.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
            image = reinterpret_cast<uintptr_t>(event.u.CreateProcessInfo.lpBaseOfImage);
            if (event.u.CreateProcessInfo.hFile) CloseHandle(event.u.CreateProcessInfo.hFile);
        } else if (event.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
            if (event.u.LoadDll.hFile) CloseHandle(event.u.LoadDll.hFile);
        } else if (event.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
            const auto& exception = event.u.Exception;
            const auto code = exception.ExceptionRecord.ExceptionCode;
            if (code != EXCEPTION_BREAKPOINT) disposition = DBG_EXCEPTION_NOT_HANDLED;
            if (code == EXCEPTION_ACCESS_VIOLATION) {
                const auto address = reinterpret_cast<uintptr_t>(exception.ExceptionRecord.ExceptionAddress);
                std::printf("original_host pid=%lu first_chance=%lu code=0x%08lx rva=0x%llx memory=0x%llx\n",
                    process.dwProcessId, exception.dwFirstChance, code,
                    static_cast<unsigned long long>(address-image),
                    static_cast<unsigned long long>(exception.ExceptionRecord.ExceptionInformation[1]));
                if (!exception.dwFirstChance) { failed = true; break; }
            }
        } else if (event.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) {
            alive = false;
            failed = event.u.ExitProcess.dwExitCode != 0;
            std::printf("original_host exit=0x%08lx\n", event.u.ExitProcess.dwExitCode);
        }
        ContinueDebugEvent(event.dwProcessId, event.dwThreadId, disposition);
    }
    if (alive) {
        TerminateProcess(process.hProcess, 0);
        // Complete pending debug notifications so process resources release.
        DEBUG_EVENT event{};
        while (WaitForDebugEvent(&event, 500)) {
            ContinueDebugEvent(event.dwProcessId, event.dwThreadId, DBG_CONTINUE);
            if (event.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) break;
        }
    }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    std::printf("original_host fatal=%d, no translation loaded\n", failed);
    return failed ? 1 : 0;
}
