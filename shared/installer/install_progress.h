// The suite lends its progress control to a child for one install only.
// Validate the owner PID, native control class and random window property before
// posting a bounded PBM_SETPOS. No worker thread, file polling or persistent state.
#pragma once
#include <commctrl.h>
#include <bcrypt.h>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "bcrypt.lib")

namespace {
constexpr wchar_t progressToken[] = L"JangaFXChinese.InstallProgress.Token";

bool progressWindow(HWND window, DWORD owner) noexcept {
    DWORD actual = 0;
    wchar_t name[64]{};
    return IsWindow(window) && GetWindowThreadProcessId(window, &actual) && actual == owner &&
        GetClassNameW(window, name, 64) &&
        (_wcsicmp(name, L"msctls_progress32") == 0 || _wcsicmp(name, L"TNewProgressBar") == 0);
}
}

extern "C" __declspec(dllexport) BOOL __stdcall CreateInstallProgress(
    HWND window, int base, int span, wchar_t* channel, unsigned capacity) {
    if (!channel || capacity < 128 || base < 0 || span < 1 || base > 65535 - span ||
        !progressWindow(window, GetCurrentProcessId())) return FALSE;
    unsigned token = 0;
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&token), sizeof(token), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0 ||
        !token || !SetPropW(window, progressToken,
        reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(token)))) return FALSE;
    const int written = swprintf_s(channel, capacity, L"%lu:%llu:%d:%d:%u", GetCurrentProcessId(),
        static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(window)), base, span, token);
    if (written < 0) { RemovePropW(window, progressToken); return FALSE; }
    return TRUE;
}

extern "C" __declspec(dllexport) int __stdcall CloseInstallProgress(HWND window) {
    if (!progressWindow(window, GetCurrentProcessId())) return -1;
    RemovePropW(window, progressToken);
    // Exec has waited for child exit. Drain its final queued updates before the
    // parent advances to the next product, so a stale message cannot regress it.
    MSG message{};
    while (PeekMessageW(&message, window, PBM_SETPOS, PBM_SETPOS, PM_REMOVE))
        SendMessageW(window, PBM_SETPOS, message.wParam, message.lParam);
    return static_cast<int>(SendMessageW(window, PBM_GETPOS, 0, 0));
}

extern "C" __declspec(dllexport) BOOL __stdcall ReportInstallProgress(
    const wchar_t* channel, int current, int maximum) {
    if (!channel || wcsnlen_s(channel, 128) >= 128 || current < 0 || maximum <= 0 || current > maximum)
        return FALSE;
    unsigned owner = 0, token = 0;
    unsigned long long address = 0;
    int base = 0, span = 0;
    wchar_t extra = 0;
    if (swscanf_s(channel, L"%u:%llu:%d:%d:%u%c", &owner, &address, &base, &span, &token, &extra, 1u) != 5 ||
        !token || base < 0 || span < 1 || span > 65535 || base > 65535 - span)
        return FALSE;
    const auto window = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(address));
    if (!progressWindow(window, owner) || reinterpret_cast<ULONG_PTR>(GetPropW(window, progressToken)) != token)
        return FALSE;
    // Leave the final unit for successful child exit and post-install actions.
    const auto portion = static_cast<long long>(span) * current / maximum;
    const int position = base + static_cast<int>(portion < span ? portion : span - 1);
    return PostMessageW(window, PBM_SETPOS, static_cast<WPARAM>(position), 0);
}
