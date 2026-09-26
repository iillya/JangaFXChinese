#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../../../shared/ui/menu_controls.h"
#include <cassert>
#include <iostream>

namespace {
int toggles = 0;
int passedCharacters = 0;
void toggled() { ++toggles; }
LRESULT CALLBACK observeCharacters(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (message == WM_CHAR || message == WM_SYSCHAR) ++passedCharacters;
    return DefSubclassProc(window, message, wParam, lParam);
}
INT_PTR CALLBACK saveDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    const auto result = JangaFXMenuControls::dialogProc(dialog, message, wParam, lParam);
    if (message == WM_INITDIALOG) {
        assert(GetDlgItem(dialog, 202));
        JangaFXMenuControls::dialogProc(dialog, WM_COMMAND, 203, 0);
        assert(JangaFXMenuControls::pendingShortcut == VK_F3);
        JangaFXMenuControls::dialogProc(dialog, WM_COMMAND, 202, 0);
        JangaFXMenuControls::captureKey(dialog, VK_ESCAPE, 0, 0);
        assert(!JangaFXMenuControls::listening && JangaFXMenuControls::pendingShortcut == VK_F3);
        JangaFXMenuControls::dialogProc(dialog, WM_COMMAND, 202, 0);
        JangaFXMenuControls::captureKey(dialog, VK_F8, 0, HOTKEYF_CONTROL);
        // End during initialization, before the test dialog can become visible.
        JangaFXMenuControls::dialogProc(dialog, WM_COMMAND, IDOK, 0);
    }
    return result;
}
}
int main() {
    wchar_t temporary[MAX_PATH]{}, file[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, temporary));
    assert(GetTempFileNameW(temporary, L"EGC", 0, file));
    const auto instance = GetModuleHandleW(nullptr);
    JangaFXMenuControls::initialize(instance, file, toggled);
    assert(JangaFXMenuControls::shortcut == VK_F3);
    HWND host = CreateWindowExW(0, L"STATIC", L"Test", WS_OVERLAPPEDWINDOW,
        0, 0, 600, 300, nullptr, nullptr, instance, nullptr);
    assert(host);
    assert(SetWindowSubclass(host, observeCharacters, 2, 0));
    assert(SetWindowSubclass(host, JangaFXMenuControls::windowProc,
        JangaFXMenuControls::subclassId, 0));
    SendMessageW(host, WM_KEYDOWN, VK_F3, 0);
    SendMessageW(host, WM_KEYDOWN, VK_F3, 1LL << 30);
    SendMessageW(host, WM_KEYUP, VK_F3, 0);
    assert(toggles == 1); // Holding the shortcut must not repeatedly toggle.
    SendMessageW(host, WM_KEYDOWN, VK_F4, 0);
    assert(toggles == 1);
    JangaFXMenuControls::shortcut = 'A';
    constexpr LPARAM scanA = 0x1eLL << 16, scanB = 0x30LL << 16;
    SendMessageW(host, WM_KEYDOWN, 'A', scanA);
    SendMessageW(host, WM_CHAR, 'a', scanA);
    SendMessageW(host, WM_KEYUP, 'A', scanA);
    SendMessageW(host, WM_SYSCHAR, 'a', scanA); // Even a queued character after key-up stays consumed.
    assert(toggles == 2 && passedCharacters == 0);
    SendMessageW(host, WM_KEYDOWN, 'B', scanB);
    SendMessageW(host, WM_CHAR, 'b', scanB);
    assert(passedCharacters == 1);
    JangaFXMenuControls::shortcut = VK_F3;
    SendMessageW(host, WM_KEYDOWN, 'A', scanA);
    SendMessageW(host, WM_CHAR, 'a', scanA);
    assert(passedCharacters == 2); // A later unbound press must be delivered.
    assert(DialogBoxParamW(instance, MAKEINTRESOURCEW(201), host, saveDialog, 0) == IDOK);
    assert(JangaFXMenuControls::shortcut == MAKEWORD(VK_F8, HOTKEYF_CONTROL));
    assert(GetPrivateProfileIntW(L"Display", L"Hotkey", 0, file) == MAKEWORD(VK_F8, HOTKEYF_CONTROL));
    DestroyWindow(host);
    DeleteFileW(file);
    std::cout << "PASS: hidden dialog/resource/save, repeat suppression, shortcut character suppression, unrelated key passthrough\n";
}

