#pragma once
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <filesystem>
#include <string>
#include <algorithm>

namespace EmberGenMenuControls {
inline HINSTANCE module = nullptr;
inline HWND host = nullptr;
inline HCURSOR handCursor = nullptr;
inline RECT language{}, author{};
inline ULONGLONG lastFrame = 0;
inline bool rightPressed = false, dialogOpen = false;
inline UINT consumedKey = 0;
inline UINT consumedScan = 0;
inline WORD shortcut = VK_F3;
inline std::filesystem::path settings;
inline void (*toggle)() = nullptr;
inline constexpr UINT_PTR subclassId = 0x4547434e;

inline bool cursorPoint(HWND window, POINT& point) {
    if (dialogOpen || GetTickCount64() - lastFrame > 1000) return false;
    return GetCursorPos(&point) && ScreenToClient(window, &point);
}
inline bool inside(HWND window, const RECT& rect) {
    POINT point{};
    return cursorPoint(window, point) && PtInRect(&rect, point);
}

#include "shortcut_dialog.inl"

inline LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR, DWORD_PTR) {
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, windowProc, subclassId);
        if (host == window) host = nullptr;
    }
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE) {
        consumedKey = 0; consumedScan = 0; rightPressed = false;
    }
    // TranslateMessage can queue a character before this subclass receives
    // the key-down. Consume only that scan code, including a delayed character
    // after key-up; the next unrelated key-down clears this association.
    const auto scan = static_cast<UINT>((static_cast<ULONG_PTR>(lParam) >> 16) & 0x1ff);
    if ((message == WM_CHAR || message == WM_SYSCHAR || message == WM_DEADCHAR || message == WM_SYSDEADCHAR) &&
        consumedScan && scan == consumedScan) return 0;
    if (message == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
        POINT point{};
        if (cursorPoint(window, point) && (PtInRect(&language, point) || PtInRect(&author, point))) {
            SetCursor(handCursor); return TRUE;
        }
    }
    if (message == WM_RBUTTONDOWN && inside(window, language)) {
        rightPressed = true; return 0;
    }
    if (message == WM_RBUTTONUP && rightPressed) {
        rightPressed = false;
        if (inside(window, language)) {
            dialogOpen = true;
            DialogBoxParamW(module, MAKEINTRESOURCEW(201), window, dialogProc, 0);
            dialogOpen = false;
        }
        return 0;
    }
    if (message == WM_CONTEXTMENU && inside(window, language)) return 0;
    if (!dialogOpen && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)) {
        if (consumedKey == wParam && (lParam & (1LL << 30))) return 0;
        consumedScan = 0;
        BYTE modifiers = 0;
        if (GetKeyState(VK_CONTROL) & 0x8000) modifiers |= HOTKEYF_CONTROL;
        if (GetKeyState(VK_SHIFT) & 0x8000) modifiers |= HOTKEYF_SHIFT;
        if (GetKeyState(VK_MENU) & 0x8000) modifiers |= HOTKEYF_ALT;
        if (wParam == LOBYTE(shortcut) && modifiers == (HIBYTE(shortcut) & 7) &&
            !(GetKeyState(VK_LWIN) & 0x8000) && !(GetKeyState(VK_RWIN) & 0x8000)) {
            if (!(lParam & (1LL << 30)) && toggle) toggle();
            consumedKey = static_cast<UINT>(wParam); consumedScan = scan; return 0;
        }
    }
    if ((message == WM_KEYUP || message == WM_SYSKEYUP) && consumedKey && wParam == consumedKey) {
        consumedKey = 0; return 0;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

inline BOOL CALLBACK findHost(HWND window, LPARAM) {
    wchar_t name[128]{}; GetClassNameW(window, name, 128);
    if (wcscmp(name, L"SDL_app") == 0 && IsWindowVisible(window)) {
        if (SetWindowSubclass(window, windowProc, subclassId, 0)) host = window;
        return FALSE;
    }
    return TRUE;
}

inline void initialize(HINSTANCE instance, const std::filesystem::path& path, void (*callback)()) {
    module = instance; settings = path; toggle = callback;
    handCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32649));
    if (!path.empty()) {
        const UINT value = GetPrivateProfileIntW(L"Display", L"Hotkey", VK_F3, path.c_str());
        if (value <= 0xffff && LOBYTE(value)) shortcut = static_cast<WORD>(value);
    }
}

inline void update(const RECT& languageRect, const RECT& authorRect) {
    // Called on the host UI thread, avoiding cross-thread subclassing.
    if (!host) EnumThreadWindows(GetCurrentThreadId(), findHost, 0);
    language = languageRect; author = authorRect; lastFrame = GetTickCount64();
    POINT point{};
    if (host && cursorPoint(host, point) && (PtInRect(&language, point) || PtInRect(&author, point))) SetCursor(handCursor);
}
}
