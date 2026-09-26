#define wWinMain auditedLauncherEntry
#include "../core/launcher.cpp"
#undef wWinMain
#include <cassert>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <iterator>

void testHookStartup(const wchar_t* dll, const wchar_t* logsRoot, bool lazy, bool profiling = false, bool defaults = false, bool sizeReuse = true) {
    // The real host's main thread remains suspended throughout. No window,
    // project, simulation or existing user process is touched by this test.
    const std::wstring host = L"C:\\Program Files\\JangaFX\\EmberGen\\EmberGen.exe";
    std::wstring command = L"\"" + host + L"\"";
    const std::wstring directory = JangaFXLauncher::parentDirectory(host);
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA", logsRoot));
    assert(SetEnvironmentVariableW(L"EMBERGEN_CHINESE_DIAGNOSTICS", L"0"));
    assert(SetEnvironmentVariableW(L"EMBERGEN_CHINESE_PROFILE", profiling ? L"1" : L"0"));
    assert(SetEnvironmentVariableW(L"EMBERGEN_CHINESE_LAZY_GLYPHS", defaults ? nullptr : (lazy ? L"1" : L"0")));
    assert(SetEnvironmentVariableW(L"EMBERGEN_CHINESE_SHARE_FONTS", defaults ? nullptr : (lazy ? L"1" : L"0")));
    assert(SetEnvironmentVariableW(L"EMBERGEN_CHINESE_REUSE_PIXEL_SIZE",sizeReuse ? nullptr : L"0"));
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    assert(CreateProcessW(host.c_str(), command.data(), nullptr, nullptr, FALSE,
                          CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, directory.c_str(), &startup, &child));
    wchar_t readyName[96]{}, failedName[96]{};
    swprintf_s(readyName, L"Local\\EmberGenChineseHookReady_%lu", child.dwProcessId);
    swprintf_s(failedName, L"Local\\EmberGenChineseHookFailed_%lu", child.dwProcessId);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, readyName);
    HANDLE failed = CreateEventW(nullptr, TRUE, FALSE, failedName);
    const SIZE_T size = (wcslen(dll) + 1) * sizeof(wchar_t);
    void* argument = VirtualAllocEx(child.hProcess, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    SIZE_T written = 0;
    const bool copied = argument && WriteProcessMemory(child.hProcess, argument, dll, size, &written) && written == size;
    const auto entry = JangaFXLauncher::resolveLoadLibraryEntryPoint(child.dwProcessId);
    HANDLE thread = copied && entry && ready && failed ? CreateRemoteThread(child.hProcess, nullptr, 0, entry, argument, 0, nullptr) : nullptr;
    DWORD result = 0;
    const bool loaded = thread && WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0 && GetExitCodeThread(thread, &result) && result;
    HANDLE events[] = {ready, failed, child.hProcess};
    const bool initialized = loaded && WaitForMultipleObjects(3, events, FALSE, 10000) == WAIT_OBJECT_0;
    TerminateProcess(child.hProcess, 0);
    WaitForSingleObject(child.hProcess, 5000);
    if (thread) CloseHandle(thread);
    if (ready) CloseHandle(ready);
    if (failed) CloseHandle(failed);
    CloseHandle(child.hThread); CloseHandle(child.hProcess);
    assert(initialized);
    const auto logs = std::filesystem::path(logsRoot) / L"EmberGenChinese/logs";
    const auto processSuffix = L"-" + std::to_wstring(child.dwProcessId) + L".txt";
    std::ifstream status(logs / (L"startup" + processSuffix));
    const std::string text((std::istreambuf_iterator<char>(status)), {});
    assert(text.find("code=0") != std::string::npos);
    std::ifstream compatibility(logs / (L"compatibility" + processSuffix));
    const std::string details((std::istreambuf_iterator<char>(compatibility)), {});
    assert(details.find("core=1 wrap=1 menu=1") != std::string::npos);
    assert(details.find("reuse_outlines_requested=1 reuse_outlines_hook=1") != std::string::npos);
    assert(details.find(sizeReuse ? "reuse_pixel_size_requested=1 reuse_pixel_size_hook=1" :
                                   "reuse_pixel_size_requested=0 reuse_pixel_size_hook=0") != std::string::npos);
    assert(details.find(defaults || lazy ? "shared_replacement_fonts=1" : "shared_replacement_fonts=0") != std::string::npos);
    assert(details.find(lazy ? "lazy_ascii_requested=1 lazy_ascii_prefill=1" :
                              "lazy_ascii_requested=0 lazy_ascii_prefill=0") != std::string::npos);
    assert(!std::filesystem::exists(logs / L"display-captured.json"));
    if (profiling) assert(details.find("glyph_build_profile=1") != std::string::npos);
    std::cout << "PASS: real host suspended startup, dictionary/fonts/hooks/ready status; lazy glyphs="
              << lazy << "; defaults=" << defaults << "; no GUI or capture\n";
}

int wmain(int argc, wchar_t** argv) {
    const auto exe = JangaFXLauncher::executablePath();
    std::wstring command = L"\"" + exe + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    assert(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                          CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child));
    const auto entry = JangaFXLauncher::resolveLoadLibraryEntryPoint(child.dwProcessId);
    constexpr wchar_t module[] = L"kernel32.dll";
    void* argument = VirtualAllocEx(child.hProcess, nullptr, sizeof(module), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    SIZE_T written = 0;
    const bool copied = argument && WriteProcessMemory(child.hProcess, argument, module, sizeof(module), &written);
    HANDLE thread = entry && copied ? CreateRemoteThread(child.hProcess, nullptr, 0, entry, argument, 0, nullptr) : nullptr;
    DWORD result = 0;
    const bool loaded = thread && WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0 && GetExitCodeThread(thread, &result) && result;
    const bool resolvedAfter = loaded && JangaFXLauncher::resolveLoadLibraryEntryPoint(child.dwProcessId) == entry;
    // Only this test's suspended child is terminated; its main function never runs.
    TerminateProcess(child.hProcess, 0);
    WaitForSingleObject(child.hProcess, 5000);
    if (thread) CloseHandle(thread);
    CloseHandle(child.hThread); CloseHandle(child.hProcess);
    assert(loaded && resolvedAfter);
    std::cout << "PASS: LoadLibraryW resolved and executed in a fresh suspended child; initialized lookup matches\n";
    if (argc == 3 || argc == 4) {
        const bool profiling = argc == 4 && wcscmp(argv[3], L"--profile") == 0;
        testHookStartup(argv[1], argv[2], true, profiling);
        testHookStartup(argv[1], argv[2], false, profiling);
        testHookStartup(argv[1], argv[2], true, profiling, true);
        testHookStartup(argv[1], argv[2], true, profiling, false, false);
    }
}
