#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <psapi.h>

namespace JangaFXExceptions {
inline wchar_t directory[2048]{};
inline std::atomic<unsigned> reports{0};
inline MODULEINFO hostImage{}, hookImage{};
inline char hostName[256]{};
inline void write(HANDLE file, const char* text, unsigned count) noexcept {
    DWORD written = 0;
    WriteFile(file,text,count,&written,nullptr);
}
inline void address(HANDLE file, const void* value) noexcept {
    // No module lookup, loader locks or allocation inside the exception handler.
    const auto offset=reinterpret_cast<uintptr_t>(value);
    uintptr_t base=0; const char* name="other";
    for (const auto* image : {&hostImage,&hookImage}) {
        const auto start=reinterpret_cast<uintptr_t>(image->lpBaseOfDll);
        if (offset>=start && offset-start<image->SizeOfImage) {
            base=start; name=image==&hostImage?hostName:"JangaFXChineseHook.dll"; break;
        }
    }
    char line[512]{};
    const int length = sprintf_s(line,"%s address=0x%llx offset=0x%llx\r\n",name,
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(value)),
        static_cast<unsigned long long>(offset-base));
    if (length>0) write(file,line,static_cast<unsigned>(length));
}
inline LONG WINAPI observe(EXCEPTION_POINTERS* value) noexcept {
    // Some applications catch first-chance exceptions. Record the event without
    // handling it or changing the original crash/error behavior. Hard cap: 8.
    if (!value || !value->ExceptionRecord || !value->ContextRecord || !directory[0] ||
        value->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const auto index=reports.fetch_add(1,std::memory_order_relaxed);
    if (index>=8) return EXCEPTION_CONTINUE_SEARCH;
    wchar_t path[2048]{};
    if (swprintf_s(path,L"%s\\exception-%lu-%u.txt",directory,GetCurrentProcessId(),index)<0) return EXCEPTION_CONTINUE_SEARCH;
    const HANDLE file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) return EXCEPTION_CONTINUE_SEARCH;
    const auto record=value->ExceptionRecord;
    const auto c=value->ContextRecord;
    char line[512]{};
    const int length=sprintf_s(line,
        "first_chance=1 code=0x%08lx thread=%lu access=%llu memory=0x%llx\r\nrcx=%llx rdx=%llx r8=%llx r9=%llx rdi=%llx rsi=%llx rsp=%llx\r\n",
        record->ExceptionCode,GetCurrentThreadId(),
        record->NumberParameters>=2?static_cast<unsigned long long>(record->ExceptionInformation[0]):0,
        record->NumberParameters>=2?static_cast<unsigned long long>(record->ExceptionInformation[1]):0,
        c->Rcx,c->Rdx,c->R8,c->R9,c->Rdi,c->Rsi,c->Rsp);
    if (length>0) write(file,line,static_cast<unsigned>(length));
    address(file,record->ExceptionAddress);
    void* stack[32]{};
    const auto count=CaptureStackBackTrace(0,static_cast<DWORD>(std::size(stack)),stack,nullptr);
    for (unsigned i=0;i<count;++i) address(file,stack[i]);
    CloseHandle(file);
    return EXCEPTION_CONTINUE_SEARCH;
}
inline bool initialize(const std::filesystem::path& logs, HMODULE hook) noexcept {
    try {
        if (logs.empty() || !logs.is_absolute() || logs.native().size()>=std::size(directory)-80) return false;
        if (!K32GetModuleInformation(GetCurrentProcess(),GetModuleHandleW(nullptr),&hostImage,sizeof(hostImage)) ||
            !K32GetModuleInformation(GetCurrentProcess(),hook,&hookImage,sizeof(hookImage))) return false;
        wchar_t path[2048]{};
        if (!GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)))) return false;
        const wchar_t* basename=path;
        for (auto p=path;*p;++p) if (*p==L'\\' || *p==L'/') basename=p+1;
        if (!WideCharToMultiByte(CP_UTF8,0,basename,-1,hostName,static_cast<int>(std::size(hostName)),nullptr,nullptr)) return false;
        std::error_code error;
        std::filesystem::create_directories(logs,error);
        if (error || wcscpy_s(directory,logs.c_str())!=0) return false;
        return AddVectoredExceptionHandler(0,observe)!=nullptr;
    } catch (...) { return false; }
}
}
