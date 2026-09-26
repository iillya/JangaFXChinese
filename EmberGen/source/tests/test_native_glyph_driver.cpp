// Never resume this test-owned host. The worker publishes after comparisons.
#include "../../../shared/runtime/launcher_support.h"
#include <filesystem>
#include <fstream>
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    const std::wstring host = argv[1], dll = argv[2];
    if (!std::filesystem::is_regular_file(host) || !std::filesystem::is_regular_file(dll)) return 3;
    std::wstring command = L"\"" + host + L"\"";
    const auto directory = std::filesystem::path(host).parent_path().wstring();
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(host.c_str(),command.data(),nullptr,nullptr,FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW,nullptr,directory.c_str(),&startup,&child)) return 4;
    wchar_t readyName[96]{}, failedName[96]{};
    swprintf_s(readyName,L"Local\\EmberGenChineseHookReady_%lu",child.dwProcessId);
    swprintf_s(failedName,L"Local\\EmberGenChineseHookFailed_%lu",child.dwProcessId);
    HANDLE ready = CreateEventW(nullptr,TRUE,FALSE,readyName);
    HANDLE failed = CreateEventW(nullptr,TRUE,FALSE,failedName);
    const SIZE_T bytes = (dll.size()+1)*sizeof(wchar_t);
    void* argument = VirtualAllocEx(child.hProcess,nullptr,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    SIZE_T written = 0;
    auto loader = JangaFXLauncher::resolveLoadLibraryEntryPoint(child.dwProcessId);
    HANDLE thread = ready && failed && argument && loader &&
        WriteProcessMemory(child.hProcess,argument,dll.c_str(),bytes,&written) && written == bytes ?
        CreateRemoteThread(child.hProcess,nullptr,0,loader,argument,0,nullptr) : nullptr;
    DWORD loaded = 0;
    const bool mapped = thread && WaitForSingleObject(thread,10000) == WAIT_OBJECT_0 &&
        GetExitCodeThread(thread,&loaded) && loaded;
    HANDLE events[] = {ready,failed,child.hProcess};
    const bool passed = mapped && WaitForMultipleObjects(3,events,FALSE,20000) == WAIT_OBJECT_0;
    TerminateProcess(child.hProcess,0); WaitForSingleObject(child.hProcess,5000);
    if (thread) CloseHandle(thread);
    if (ready) CloseHandle(ready);
    if (failed) CloseHandle(failed);
    CloseHandle(child.hThread); CloseHandle(child.hProcess);
    std::cout << "native glyph worker pid=" << child.dwProcessId << " passed=" << passed << '\n';
    return passed ? 0 : 1;
}
