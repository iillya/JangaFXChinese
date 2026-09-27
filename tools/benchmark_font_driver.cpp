// Runs only its own disposable host; no mouse, keyboard or existing windows.
#include "../shared/runtime/launcher_support.h"
#include <filesystem>
#include <iostream>
int wmain(int argc,wchar_t** argv) {
    if (argc != 3) return 2;
    const std::wstring host = argv[1], dll = argv[2];
    if (!std::filesystem::is_regular_file(host) || !std::filesystem::is_regular_file(dll)) return 3;
    std::wstring command = L"\"" + host + L"\"";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); startup.dwFlags = STARTF_USESHOWWINDOW; startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    const auto cwd = std::filesystem::path(host).parent_path().wstring();
    if (!CreateProcessW(host.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED | CREATE_NO_WINDOW,nullptr,cwd.c_str(),&startup,&process)) return 4;
    HANDLE events[3]{};
    const wchar_t* kinds[] = {L"Ready",L"Failed",L"Done"};
    for (size_t i = 0; i < 3; ++i) { wchar_t name[100]{}; swprintf_s(name,L"Local\\FontPipeline%s_%lu",kinds[i],process.dwProcessId); events[i] = CreateEventW(nullptr,TRUE,FALSE,name); }
    const auto bytes = (dll.size() + 1) * sizeof(wchar_t); SIZE_T written = 0;
    void* remote = VirtualAllocEx(process.hProcess,nullptr,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    auto loader = JangaFXLauncher::resolveLoadLibraryEntryPoint(process.dwProcessId);
    HANDLE thread = remote && loader && WriteProcessMemory(process.hProcess,remote,dll.c_str(),bytes,&written) && written == bytes ?
        CreateRemoteThread(process.hProcess,nullptr,0,loader,remote,0,nullptr) : nullptr;
    DWORD loaded = 0;
    bool passed = thread && WaitForSingleObject(thread,10000) == WAIT_OBJECT_0 && GetExitCodeThread(thread,&loaded) && loaded &&
        events[0] && events[1] && events[2] && WaitForMultipleObjects(2,events,FALSE,20000) == WAIT_OBJECT_0;
    if (passed) {
        ResumeThread(process.hThread);
        HANDLE complete[] = {events[2],events[1],process.hProcess};
        passed = WaitForMultipleObjects(3,complete,FALSE,45000) == WAIT_OBJECT_0;
    }
    DWORD code = 0; GetExitCodeProcess(process.hProcess,&code);
    TerminateProcess(process.hProcess,0); WaitForSingleObject(process.hProcess,5000);
    if (thread) CloseHandle(thread);
    for (HANDLE event : events) if (event) CloseHandle(event);
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    std::cout << "font pipeline pid=" << process.dwProcessId << " passed=" << passed << " host_exit=0x" << std::hex << code << '\n';
    return passed ? 0 : 1;
}
