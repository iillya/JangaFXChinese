// ============================================================================
//  EmberGen Chinese Localizer - Launcher
// ============================================================================
//  EmberGen itself does not support runtime injection, so this launcher:
//    1. starts EmberGen.exe in a suspended state
//    2. injects EmberGenChineseHook.dll via a remote LoadLibraryW thread
//    3. waits for the DLL to signal that hooks were installed
//    4. resumes the main thread (or aborts cleanly if installation failed)
//  The original program files are never modified.
// ============================================================================

#include <Windows.h>
#include <TlHelp32.h>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#include "frame_capture_launcher.h"

#ifdef EMBERGEN_PROFILE_BUILD
extern "C" __declspec(dllexport) const char* EmberGenChineseDiagnosticLauncher() { return "diagnostic"; }
#endif

namespace {

// Returns the directory component of a path (everything before the last \ or /).
std::wstring GetParentDirectory(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : path.substr(0, slash);
}

void ShowLauncherError(const wchar_t* message) {
    MessageBoxW(nullptr, message, L"EmberGen 中文补丁", MB_OK | MB_ICONERROR);
}

LPTHREAD_START_ROUTINE ResolveLoadLibraryEntryPoint(DWORD processId) {
    HMODULE localKernel = GetModuleHandleW(L"kernel32.dll");
    if (!localKernel) return nullptr;
    FARPROC localFunction = GetProcAddress(localKernel, "LoadLibraryW");
    if (!localFunction) return nullptr;
    // An export may be forwarded to KernelBase. Compute the RVA relative to
    // the module actually containing the resolved function, not kernel32.
    HMODULE owner = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(localFunction), &owner)) return nullptr;
    wchar_t ownerPath[32768]{};
    if (!GetModuleFileNameW(owner, ownerPath, 32768)) return nullptr;
    const wchar_t* ownerName = wcsrchr(ownerPath, L'\\');
    ownerName = ownerName ? ownerName + 1 : ownerPath;
    const uintptr_t functionRva = reinterpret_cast<uintptr_t>(localFunction) -
                                  reinterpret_cast<uintptr_t>(owner);
    HANDLE snapshot = CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, processId);
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W module{};
        module.dwSize = sizeof(module);
        if (Module32FirstW(snapshot, &module)) {
            do {
                if (_wcsicmp(module.szModule, ownerName) == 0 && functionRva < module.modBaseSize) {
                    CloseHandle(snapshot);
                    return reinterpret_cast<LPTHREAD_START_ROUTINE>(
                        reinterpret_cast<uintptr_t>(module.modBaseAddr) +
                        functionRva);
                }
            } while (Module32NextW(snapshot, &module));
        }
        CloseHandle(snapshot);
    }
    // A newly created suspended process can temporarily reject module
    // snapshots on some Windows builds.  Both processes have the same
    // architecture share KnownDLL mappings within this boot. In a suspended
    // process these pages may not exist until the new thread runs the loader;
    // VirtualQueryEx/ReadProcessMemory here would reject valid fresh processes.
    // Restrict the fallback to the Windows modules which own LoadLibraryW.
    return _wcsicmp(ownerName, L"kernel32.dll") == 0 || _wcsicmp(ownerName, L"KernelBase.dll") == 0
        ? reinterpret_cast<LPTHREAD_START_ROUTINE>(localFunction) : nullptr;
}

std::wstring GetExecutablePath() {
    std::vector<wchar_t> buffer(1024);
    while (buffer.size() <= 32768) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                                (DWORD)buffer.size());
        if (!length) return L"";
        if (length < buffer.size() - 1) return std::wstring(buffer.data(), length);
        buffer.resize(buffer.size() * 2);
    }
    return L"";
}

bool IsRegularFile(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring FindEmberGenRoot(const std::wstring& startDirectory) {
    std::wstring directory = startDirectory;
    for (int depth = 0; depth < 10; ++depth) {
        if (IsRegularFile(directory + L"\\EmberGen.exe")) return directory;
        const std::wstring parent = GetParentDirectory(directory);
        if (parent.empty() || parent == directory) break;
        directory = parent;
    }
    const std::wstring installed = L"C:\\Program Files\\JangaFX\\EmberGen";
    return IsRegularFile(installed + L"\\EmberGen.exe") ? installed : L"";
}

} // namespace

int APIENTRY wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE,
                      _In_ PWSTR commandLine, _In_ int) {
#ifdef EMBERGEN_PROFILE_BUILD
    // The separate diagnostic launcher needs no hotkey or manual environment
    // setup. Variables belong only to this launcher and its child process.
    if (!SetEnvironmentVariableW(L"EMBERGEN_CHINESE_PROFILE", L"1") ||
        !SetEnvironmentVariableW(L"EMBERGEN_CHINESE_DIAGNOSTICS", L"0")) {
        ShowLauncherError(L"无法设置本次诊断环境，请重新启动性能检测版。");
        return 1;
    }
#endif
    // --- Locate files -------------------------------------------------------
    const std::wstring ownPath = GetExecutablePath();
    const std::wstring pluginDir = GetParentDirectory(ownPath);
    const std::wstring dllPath   = pluginDir + L"\\EmberGenChineseHook.dll";

    // Find EmberGen's root by walking up from the launcher's own folder until
    // EmberGen.exe is found.  The launcher is no longer tied to data\plugin\,
    // so it can live anywhere (and no longer creates a plugin-menu entry).
    const std::wstring embergenRoot = FindEmberGenRoot(pluginDir);
    const std::wstring exePath = embergenRoot + L"\\EmberGen.exe";

    if (embergenRoot.empty() || !IsRegularFile(dllPath)) {
        ShowLauncherError(L"找不到 EmberGen 或汉化 DLL，请重新安装汉化插件。");
        return 1;
    }

    // --- Start EmberGen suspended -------------------------------------------
    STARTUPINFOW startupInfo = {};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo = {};

    // Preserve file paths and any other arguments handed to this launcher.
    // EmberGen must receive the original project path unchanged.
    std::wstring childCommandLine = L"\"" + exePath + L"\"";
    if (commandLine && *commandLine) {
        childCommandLine += L" ";
        childCommandLine += commandLine;
    }
    std::vector<wchar_t> mutableCommandLine(childCommandLine.begin(),
                                             childCommandLine.end());
    mutableCommandLine.push_back(L'\0');

    if (!CreateProcessW(exePath.c_str(), mutableCommandLine.data(),
                        nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED, nullptr, embergenRoot.c_str(),
                        &startupInfo, &processInfo)) {
        ShowLauncherError(L"无法启动 EmberGen。");
        return 2;
    }

    // --- Inject the hook DLL ------------------------------------------------
    wchar_t readyEventName[96];
    swprintf_s(readyEventName, L"Local\\EmberGenChineseHookReady_%lu",
               processInfo.dwProcessId);
    HANDLE readyEvent = CreateEventW(nullptr, TRUE, FALSE, readyEventName);
    wchar_t failedEventName[96];
    swprintf_s(failedEventName, L"Local\\EmberGenChineseHookFailed_%lu", processInfo.dwProcessId);
    HANDLE failedEvent = CreateEventW(nullptr, TRUE, FALSE, failedEventName);

    const SIZE_T dllPathBytes = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remoteDllPath = VirtualAllocEx(processInfo.hProcess, nullptr, dllPathBytes,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

    SIZE_T written = 0;
    const bool dllPathWritten = readyEvent && failedEvent && remoteDllPath &&
        WriteProcessMemory(processInfo.hProcess, remoteDllPath, dllPath.c_str(),
                           dllPathBytes, &written) && written == dllPathBytes;

    const auto loadLibrary = ResolveLoadLibraryEntryPoint(processInfo.dwProcessId);
    HANDLE remoteThread = nullptr;
    if (dllPathWritten && loadLibrary) {
        remoteThread = CreateRemoteThread(processInfo.hProcess, nullptr, 0,
                                          loadLibrary, remoteDllPath, 0, nullptr);
    }
    const bool remoteThreadCreated = remoteThread != nullptr;

    bool hookReady = false;
    DWORD remoteLoadResult = 0;
    DWORD remoteWaitResult = WAIT_FAILED;
    DWORD readyWaitResult = WAIT_FAILED;
    if (remoteThread) {
        constexpr DWORD kStartupTimeoutMs = 30000;
        remoteWaitResult = WaitForSingleObject(remoteThread, kStartupTimeoutMs);
        if (remoteWaitResult == WAIT_OBJECT_0)
            GetExitCodeThread(remoteThread, &remoteLoadResult);
        CloseHandle(remoteThread);
        if (remoteWaitResult == WAIT_OBJECT_0 && remoteLoadResult != 0) {
            HANDLE events[] = {readyEvent, failedEvent};
            readyWaitResult = readyEvent && failedEvent ?
                WaitForMultipleObjects(2, events, FALSE, kStartupTimeoutMs) : WAIT_FAILED;
            hookReady = readyWaitResult == WAIT_OBJECT_0;
        }
    }

    // --- Finish: resume or abort --------------------------------------------
#ifdef EMBERGEN_PROFILE_BUILD
    if (hookReady) EmberGenFrameCapture::start(pluginDir, processInfo.dwProcessId);
#endif
    if (hookReady && ResumeThread(processInfo.hThread) != static_cast<DWORD>(-1)) {
        hookReady = true;
    } else {
        hookReady = false;
        TerminateProcess(processInfo.hProcess, 3);
        WaitForSingleObject(processInfo.hProcess, 5000);
        wchar_t detail[640] = {};
        swprintf_s(detail,
            L"汉化加载失败，已取消本次 EmberGen 启动。原程序文件未修改。\n"
            L"可在 %%LOCALAPPDATA%%\\EmberGenChinese\\logs 中查看启动和兼容日志。\n\n"
            L"诊断：进程=%lu，事件=%s，内存=%s，写入=%s，"
            L"远程地址=%s，远程线程=%s，"
            L"远程等待=0x%08lX，加载结果=0x%08lX，Hook 等待=0x%08lX。",
            processInfo.dwProcessId, readyEvent && failedEvent ? L"成功" : L"失败",
            remoteDllPath ? L"成功" : L"失败",
            dllPathWritten ? L"成功" : L"失败",
            loadLibrary ? L"成功" : L"失败",
            remoteThreadCreated ? L"成功" : L"失败",
            remoteWaitResult, remoteLoadResult, readyWaitResult);
        ShowLauncherError(detail);
    }

    // The remote thread can still be reading this path after a timeout.  The
    // failure path terminates the child, so let process teardown reclaim it.
    if (remoteDllPath && remoteWaitResult == WAIT_OBJECT_0)
        VirtualFreeEx(processInfo.hProcess, remoteDllPath, 0, MEM_RELEASE);
    if (readyEvent) CloseHandle(readyEvent);
    if (failedEvent) CloseHandle(failedEvent);
    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);

    return hookReady ? 0 : 3;
}
