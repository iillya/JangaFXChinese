// Development-only exception probe in a new, test-owned host process.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include "../runtime/windows_paths.h"
extern "C" __declspec(dllexport) const char* JangaFXChineseDiagnosticHook() { return "crash probe"; }
namespace {
HMODULE self;
LONG WINAPI exception(EXCEPTION_POINTERS* value) {
    if (value->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const auto folder = std::filesystem::path(JangaFXPaths::moduleFilename(self)).parent_path();
    FILE* file = nullptr;
    _wfopen_s(&file,(folder / (L"exception-" + std::to_wstring(GetCurrentProcessId()) + L".txt")).c_str(),L"a");
    if (!file) return EXCEPTION_CONTINUE_SEARCH;
    const auto c = value->ContextRecord;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    std::fprintf(file,"pid=%lu image_base=%llx exception_rva=%llx read_address=%llx\nrcx=%llx rdx=%llx r8=%llx r9=%llx rdi=%llx rsi=%llx rsp=%llx\n",
        GetCurrentProcessId(),static_cast<unsigned long long>(base),c->Rip-base,
        static_cast<unsigned long long>(value->ExceptionRecord->ExceptionInformation[1]),c->Rcx,c->Rdx,c->R8,c->R9,c->Rdi,c->Rsi,c->Rsp);
    void* frames[32]{}; const auto count = CaptureStackBackTrace(0,32,frames,nullptr);
    for (unsigned i=0;i<count;++i) {
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(frames[i]),&module)) {
            const auto name = std::filesystem::path(JangaFXPaths::moduleFilename(module)).filename().string();
            std::fprintf(file,"%s+0x%llx\n",name.c_str(),static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i])-reinterpret_cast<uintptr_t>(module)));
        }
    }
    std::fclose(file);
    return EXCEPTION_CONTINUE_SEARCH;
}
DWORD WINAPI worker(void*) {
    if (!AddVectoredExceptionHandler(1,exception)) return 1;
    const auto target = JangaFXPaths::environment(L"JANGAFX_STARTUP_TEST_HOOK");
    if (!target.empty()) return LoadLibraryW(target.c_str()) ? 0 : 1;
    wchar_t eventName[96]{};
    swprintf_s(eventName,L"Local\\JangaFXChineseHookReady_%lu",GetCurrentProcessId());
    if (HANDLE event=OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName)) { SetEvent(event); CloseHandle(event); }
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self=instance; DisableThreadLibraryCalls(instance);
        if (HANDLE thread=CreateThread(nullptr,0,worker,nullptr,0,nullptr)) CloseHandle(thread); else return FALSE;
    }
    return TRUE;
}
