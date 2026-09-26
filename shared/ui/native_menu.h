#pragma once
#include <windows.h>
#include <shellapi.h>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include "menu_controls.h"
#include "../runtime/scoped_state.h"
#include "../runtime/windows_paths.h"

// One button implementation, with two separately verified native drawing ABIs.
namespace JangaFXNativeMenu {
struct String { const char* data; intptr_t size; };
using MenuItem = void (*)(void*, void*, const String*, void*);
inline MenuItem original = nullptr;
inline void* nativeRow = nullptr;
inline void* nativeMeasure = nullptr;
inline void* nativeButton = nullptr;
inline bool legacy = false;
inline std::atomic<bool> enabled{true};
inline std::filesystem::path settings;
inline thread_local bool inserting = false;
inline bool firstDrawReported = false;

inline void toggleLanguage() {
    const bool next = !enabled.load(std::memory_order_relaxed);
    enabled.store(next, std::memory_order_relaxed);
    if (!settings.empty())
        WritePrivateProfileStringW(L"Display", L"Chinese", next ? L"1" : L"0", settings.c_str());
}

inline void initialize(HMODULE module, const wchar_t* product,
                       const unsigned char* menu, const unsigned char* row,
                       const unsigned char* measure, const unsigned char* button,
                       bool legacyABI) {
    legacy = legacyABI;
    original = reinterpret_cast<MenuItem>(const_cast<unsigned char*>(menu));
    nativeRow = const_cast<unsigned char*>(row);
    nativeMeasure = const_cast<unsigned char*>(measure);
    nativeButton = const_cast<unsigned char*>(button);
    const auto local = JangaFXPaths::environment(L"LOCALAPPDATA");
    if (!local.empty()) {
        auto folder = std::filesystem::path(local);
        // Keep EmberGen's existing settings location and user shortcut.
        folder = legacy ? folder / L"EmberGenChinese" : folder / L"JangaFXChinese" / product;
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (!error) {
            settings = folder / L"settings.ini";
            enabled.store(GetPrivateProfileIntW(L"Display", L"Chinese", 1, settings.c_str()) != 0);
        }
    }
    JangaFXMenuControls::initialize(module, settings, toggleLanguage);
}

inline DWORD WINAPI openAuthor(void*) {
    ShellExecuteW(nullptr, L"open", L"https://space.bilibili.com/281243426",
                  nullptr, nullptr, SW_SHOWNORMAL);
    return 0;
}

inline unsigned int draw(void* ui, void* context, const String& label, bool link) {
    auto* bytes = static_cast<unsigned char*>(ui);
    struct Dimension { int32_t value, auxiliary; intptr_t tag; };
    int measured = 0;
    if (legacy) {
        using Measure = int (*)(const String*, void*, void*);
        measured = reinterpret_cast<Measure>(nativeMeasure)(&label,
            *reinterpret_cast<void**>(bytes + 0x5b0), context);
    } else {
        using Measure = int (*)(void*, const String*, unsigned, void*);
        measured = reinterpret_cast<Measure>(nativeMeasure)(ui, &label, 0, context);
    }
    const auto paddingOffset = legacy ? 0x320 : 0x330;
    const int padding = *reinterpret_cast<int*>(bytes + paddingOffset);
    const int64_t width = (std::max)(0, measured) + static_cast<int64_t>(padding) * 2;
    const int32_t bounded = static_cast<int32_t>((std::clamp)(width, int64_t{1}, int64_t{32767}));
    const Dimension column{-bounded, 0, 1}, height{0, 0, 1};
    if (legacy) {
        struct LegacyDimension { intptr_t value, tag; };
        struct Slice { const void* data; intptr_t count; };
        const LegacyDimension dimension{-static_cast<intptr_t>(bounded), 1};
        const Slice columns{&dimension, 1}, rows{nullptr, 0};
        using Row = void (*)(void*, const Slice*, const Slice*, bool);
        reinterpret_cast<Row>(nativeRow)(ui, &columns, &rows, false);
    } else {
        using Row = void (*)(void*, intptr_t, const Dimension*, const Dimension*, void*);
        reinterpret_cast<Row>(nativeRow)(ui, 0, &column, &height, context);
    }
    auto& text = *reinterpret_cast<unsigned int*>(bytes + (legacy ? 0x388 : 0x398));
    auto& background = *reinterpret_cast<unsigned int*>(bytes + (legacy ? 0x3e4 : 0x3f4));
    const JangaFXState::ScopedRestore<unsigned int> restoreText(text), restoreBackground(background);
    text = 0xffffaa66u;
    background = !link && enabled.load(std::memory_order_relaxed) ? 0xff74532du : 0;
    const String empty{nullptr, 0};
    if (legacy) {
        using Button = unsigned int (*)(void*, const String*, const String*, bool, uintptr_t, void*);
        return reinterpret_cast<Button>(nativeButton)(ui, &label, &empty, false, 0, context);
    }
    using Button = unsigned int (*)(void*, const String*, const String*, bool,
                                   const String*, uintptr_t, void*);
    return reinterpret_cast<Button>(nativeButton)(ui, &label, &empty, false, &empty, 0x40, context);
}

inline RECT rectangle(const unsigned char* ui) {
    RECT box{};
    std::memcpy(&box, ui + (legacy ? 0xa28 : 0x10c0), sizeof(box));
    return {box.left, box.top, box.left + box.right, box.top + box.bottom};
}

inline void reportFirstDraw(const RECT& language, const RECT& author) noexcept {
    if (firstDrawReported || settings.empty()) return;
    firstDrawReported = true;
    try {
        const auto logs = settings.parent_path() / L"logs";
        std::error_code error;
        std::filesystem::create_directories(logs, error);
        if (error) return;
        std::ofstream out(logs / (L"menu-" + std::to_wstring(GetCurrentProcessId()) + L".txt"));
        out << "drawn=1 chinese=" << enabled.load(std::memory_order_relaxed)
            << " legacy_abi=" << legacy
            << " language=" << language.left << ',' << language.top << ',' << language.right << ',' << language.bottom
            << " author=" << author.left << ',' << author.top << ',' << author.right << ',' << author.bottom << '\n';
    } catch (...) {}
}

inline void hook(void* ui, void* navigation, const String* label, void* context) {
    original(ui, navigation, label, context);
    if (inserting || !ui || !label || label->size != 4 || !label->data ||
        std::memcmp(label->data, "Help", 4) != 0) return;
    JangaFXState::ScopedFlag guard(inserting);
    auto* bytes = static_cast<unsigned char*>(ui);
    // Preserve Help's last-item ID and rectangle. Keep live hover/active state
    // and the advanced row cursor so button clicks and menu popups both work.
    struct RestoreAnchor {
        unsigned char* address;
        unsigned char saved[24];
        explicit RestoreAnchor(unsigned char* value) noexcept : address(value) {
            std::memcpy(saved, address, sizeof(saved));
        }
        ~RestoreAnchor() noexcept { std::memcpy(address, saved, sizeof(saved)); }
    };
    const RestoreAnchor restore(bytes + (legacy ? 0xa20 : 0x10b8));
    const String language{u8"中/英", sizeof(u8"中/英") - 1};
    const String author{u8"Bilibili 神说要凑数汉化", sizeof(u8"Bilibili 神说要凑数汉化") - 1};
    const bool languageClicked = (draw(ui, context, language, false) & 1) != 0;
    const RECT languageRect = rectangle(bytes);
    const bool authorClicked = (draw(ui, context, author, true) & 1) != 0;
    const RECT authorRect = rectangle(bytes);
    JangaFXMenuControls::update(languageRect, authorRect);
    reportFirstDraw(languageRect, authorRect);
    if (languageClicked) toggleLanguage();
    if (authorClicked) {
        HANDLE thread = CreateThread(nullptr, 0, openAuthor, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
}
} // namespace JangaFXNativeMenu
