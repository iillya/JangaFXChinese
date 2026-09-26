#pragma once
#include "../../../shared/ui/native_menu.h"
#include "../core/performance_profile.h"

namespace EmberGenChineseMenu {
using String = JangaFXNativeMenu::String;
inline auto& original = JangaFXNativeMenu::original;
inline auto& enabled = JangaFXNativeMenu::enabled;
inline void initialize(HMODULE module, const unsigned char* menu, const unsigned char* row,
                       const unsigned char* measure, const unsigned char* button) {
    JangaFXNativeMenu::initialize(module, L"EmberGen", menu, row, measure, button, true);
}
inline void hook(void* ui, void* navigation, const String* label, void* context) {
    if (label && label->data && label->size == 4 && std::memcmp(label->data, "Help", 4) == 0) {
        EmberGenProfile::frame();
        EmberGenProfile::Scope profile(EmberGenProfile::Menu);
        JangaFXNativeMenu::hook(ui, navigation, label, context);
    } else {
        JangaFXNativeMenu::hook(ui, navigation, label, context);
    }
}
} // namespace EmberGenChineseMenu