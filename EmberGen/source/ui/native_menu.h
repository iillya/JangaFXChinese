#pragma once
#include <windows.h>
#include <shellapi.h>
#include <atomic>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cstring>
#include "menu_controls.h"
#include "../core/runtime_support.h"
#include "../core/performance_profile.h"

// Version-locked JUI ABI, recovered from EmberGen 1.2.10's menu_bar_item.
// Install only after validating code structure and dependencies in compatibility/hook_resolver.h.
namespace EmberGenChineseMenu {
struct String { const char* data; intptr_t size; };
struct Dimension { intptr_t value; intptr_t tag; };
struct Slice { const void* data; intptr_t count; };
using MenuItem = void (*)(void*, void*, const String*, void*);
using Row = void (*)(void*, const Slice*, const Slice*, bool);
using Measure = int (*)(const String*, void*, void*);
using Button = unsigned int (*)(void*, const String*, const String*, bool, uintptr_t, void*);
inline MenuItem original = nullptr;
inline Row row = nullptr;
inline Measure measure = nullptr;
inline Button button = nullptr;
inline std::atomic<bool> enabled{true};
inline std::filesystem::path settings, logPath;
inline thread_local bool inserting = false;
inline bool startupLogged = false;

inline void toggleLanguage() {
    const bool next = !enabled.load(std::memory_order_relaxed);
    enabled.store(next, std::memory_order_relaxed);
    if (!settings.empty())
        WritePrivateProfileStringW(L"Display", L"Chinese", next ? L"1" : L"0", settings.c_str());
}

inline void initialize(HMODULE module, const unsigned char* menuAddress, const unsigned char* rowAddress,
                       const unsigned char* measureAddress, const unsigned char* buttonAddress) {
    const auto logs = EmberGenChinese::logDirectory();
    if (!logs.empty()) logPath = EmberGenChinese::processLogPath(logs, L"native-menu");
    const auto path = JangaFXPaths::environment(L"LOCALAPPDATA");
    if (!path.empty()) {
        std::error_code error;
        const auto folder = std::filesystem::path(path) / L"EmberGenChinese";
        std::filesystem::create_directories(folder, error);
        if (!error) {
            settings = folder / L"settings.ini";
            enabled.store(GetPrivateProfileIntW(L"Display", L"Chinese", 1, settings.c_str()) != 0);
        }
    }
    original = reinterpret_cast<MenuItem>(const_cast<unsigned char*>(menuAddress));
    row = reinterpret_cast<Row>(const_cast<unsigned char*>(rowAddress));
    measure = reinterpret_cast<Measure>(const_cast<unsigned char*>(measureAddress));
    button = reinterpret_cast<Button>(const_cast<unsigned char*>(buttonAddress));
    EmberGenMenuControls::initialize(module, settings, toggleLanguage);
}

inline DWORD WINAPI openAuthor(void*) {
    ShellExecuteW(nullptr, L"open", L"https://space.bilibili.com/281243426?spm_id_from=333.1007.0.0",
                  nullptr, nullptr, SW_SHOWNORMAL);
    return 0;
}

inline unsigned int draw(void* ui, void* context, const String& label, bool link) {
    auto bytes = static_cast<unsigned char*>(ui);
    // Same auto-width row as native menu_bar_item, using the active JUI font.
    const int measured = measure(&label, *reinterpret_cast<void**>(bytes + 0x5b0), context);
    const int padding = *reinterpret_cast<int*>(bytes + 0x320);
    const Dimension dimension{-static_cast<intptr_t>((std::max)(0, measured) + padding * 2), 1};
    const Slice columns{&dimension, 1}, rows{nullptr, 0};
    row(ui, &columns, &rows, false);
    auto& textColor = *reinterpret_cast<unsigned int*>(bytes + 0x388);
    auto& background = *reinterpret_cast<unsigned int*>(bytes + 0x3e4);
    const JangaFXState::ScopedRestore<unsigned int> restoreText(textColor), restoreBackground(background);
    textColor = 0xffffaa66u;
    background = !link && enabled.load(std::memory_order_relaxed) ? 0xff74532du : 0;
    // Second string is an optional icon, empty in the native menu item too.
    const String icon{nullptr, 0};
    return button(ui, &label, &icon, false, 0, context);
}

inline void hook(void* ui, void* navigation, const String* label, void* context) {
    original(ui, navigation, label, context);
    if (inserting || !label || label->size != 4 || !label->data ||
        memcmp(label->data, "Help", 4) != 0) return;
    EmberGenProfile::frame();
    EmberGenProfile::Scope profile(EmberGenProfile::Menu);
    EmberGenChinese::ScopedFlag insertionGuard(inserting);
    auto bytes = static_cast<unsigned char*>(ui);
    // Popup opening uses the last item ID and rectangle. Preserve Help's anchor
    // while retaining the row cursor advanced by our additional native buttons.
    // 0xa18 is the live hovered ID, NOT popup metadata. Restoring it would
    // erase our buttons' hover state each frame and prevent a click sequence.
    struct RestoreAnchor {
        unsigned char* target;
        unsigned char saved[0x18];
        explicit RestoreAnchor(unsigned char* value) noexcept : target(value) {
            memcpy(saved, target, sizeof(saved));
        }
        ~RestoreAnchor() noexcept { memcpy(target, saved, sizeof(saved)); }
    };
    const RestoreAnchor restoreAnchor(bytes + 0xa20);
    const String language{u8"中/英", sizeof(u8"中/英") - 1};
    const String author{u8"Bilibili 神说要凑数汉化", sizeof(u8"Bilibili 神说要凑数汉化") - 1};
    const bool clickedLanguage = (draw(ui, context, language, false) & 1) != 0;
    const auto languageBox = *reinterpret_cast<const RECT*>(bytes + 0xa28);
    const bool clickedAuthor = (draw(ui, context, author, true) & 1) != 0;
    const auto authorBox = *reinterpret_cast<const RECT*>(bytes + 0xa28);
    // JUI stores x/y/width/height; Win32 expects left/top/right/bottom.
    const RECT languageRect{languageBox.left, languageBox.top,
        languageBox.left + languageBox.right, languageBox.top + languageBox.bottom};
    const RECT authorRect{authorBox.left, authorBox.top,
        authorBox.left + authorBox.right, authorBox.top + authorBox.bottom};
    EmberGenMenuControls::update(languageRect, authorRect);
    if (clickedLanguage) {
        toggleLanguage();
    }
    if (clickedAuthor) {
        HANDLE thread = CreateThread(nullptr, 0, openAuthor, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    if (!logPath.empty() && (!startupLogged || clickedLanguage || clickedAuthor)) {
        startupLogged = true;
        try {
            std::ofstream(logPath, std::ios::app) << "native-menu chinese=" << enabled.load() << " toggle=" << clickedLanguage
                << " author=" << clickedAuthor << '\n';
        } catch (...) {}
    }
}
}
