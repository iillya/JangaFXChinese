// ============================================================================
//  EmberGen Chinese Localizer - Launcher
// ============================================================================
//  The display hook loads through this independent launcher:
//    1. starts EmberGen.exe in a suspended state
//    2. injects EmberGenChineseHook.dll via a remote LoadLibraryW thread
//    3. waits for the DLL to signal that hooks were installed
//    4. resumes the main thread (or aborts cleanly if installation failed)
//  The original program files are never modified.
// ============================================================================

#include "../../../shared/runtime/launcher_support.h"
#include "frame_capture_launcher.h"

#ifdef EMBERGEN_PROFILE_BUILD
extern "C" __declspec(dllexport) const char* EmberGenChineseDiagnosticLauncher() { return "diagnostic"; }
#endif

namespace {

void ShowLauncherError(const wchar_t* message) {
    MessageBoxW(nullptr, message, L"EmberGen 中文补丁", MB_OK | MB_ICONERROR);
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
    const std::wstring ownPath = JangaFXLauncher::executablePath();
    const std::wstring pluginDir = JangaFXLauncher::parentDirectory(ownPath);
    const std::wstring dllPath   = pluginDir + L"\\EmberGenChineseHook.dll";

    // Find EmberGen's root by walking up from the launcher's own folder until
    // EmberGen.exe is found.  The launcher is no longer tied to data\plugin\,
    // so it can live anywhere (and no longer creates a plugin-menu entry).
    const std::wstring embergenRoot = JangaFXLauncher::findProductRoot(pluginDir, L"EmberGen");
    const std::wstring exePath = embergenRoot + L"\\EmberGen.exe";

    if (embergenRoot.empty() || !JangaFXLauncher::isRegularFile(dllPath)) {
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

    const auto loadLibrary = JangaFXLauncher::resolveLoadLibraryEntryPoint(processInfo.dwProcessId);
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
        const ULONGLONG deadline = GetTickCount64() + kStartupTimeoutMs;
        HANDLE loading[] = {remoteThread, processInfo.hProcess};
        remoteWaitResult = WaitForMultipleObjects(2, loading, FALSE, kStartupTimeoutMs);
        if (remoteWaitResult == WAIT_OBJECT_0)
            GetExitCodeThread(remoteThread, &remoteLoadResult);
        CloseHandle(remoteThread);
        if (remoteWaitResult == WAIT_OBJECT_0 && remoteLoadResult != 0) {
            HANDLE events[] = {readyEvent, failedEvent, processInfo.hProcess};
            const ULONGLONG now = GetTickCount64();
            const DWORD remaining = now < deadline ? static_cast<DWORD>(deadline - now) : 0;
            readyWaitResult = readyEvent && failedEvent ?
                WaitForMultipleObjects(3, events, FALSE, remaining) : WAIT_FAILED;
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
