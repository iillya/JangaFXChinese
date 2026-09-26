#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../ui/native_menu.h"
#include <cassert>
#include <array>
#include <iostream>

namespace {
using JangaFXNativeMenu::String;
std::array<unsigned char, 0x1600> ui{};
int menuCalls = 0, buttons = 0, rows = 0;
bool clicked = false, legacyABI = false;
void* expectedContext = reinterpret_cast<void*>(0x1234);
void* expectedNavigation = reinterpret_cast<void*>(0x5678);
unsigned& field(unsigned offset) { return *reinterpret_cast<unsigned*>(ui.data()+offset); }
void nativeMenu(void* value, void* navigation, const String*, void* context) {
    assert(value == ui.data() && navigation == expectedNavigation && context == expectedContext);
    ++menuCalls;
}
int measureLegacy(const String* text, void*, void* context) {
    assert(context == expectedContext && text->size > 0);
    return 80;
}
int measureModern(void* value, const String* text, unsigned index, void* context) {
    assert(value == ui.data() && index == 0);
    return measureLegacy(text, nullptr, context);
}
void rowLegacy(void*, const void*, const void*, bool value) { assert(!value); ++rows; }
void rowModern(void* value, intptr_t mode, const void* column, const void* height, void* context) {
    assert(value == ui.data() && mode == 0 && context == expectedContext);
    assert(*static_cast<const int*>(column) == -92);
    assert(*static_cast<const int*>(height) == 0);
    ++rows;
}
unsigned button(const String* label, const String* icon, bool flag, uintptr_t flags, void* context) {
    assert(icon && !icon->data && !icon->size && !flag && context == expectedContext);
    assert(flags == (legacyABI ? 0 : 0x40));
    const auto textOffset = legacyABI ? 0x388 : 0x398;
    const auto backgroundOffset = legacyABI ? 0x3e4 : 0x3f4;
    assert(field(textOffset) == 0xffffaa66u);
    const bool language = label->size == 7;
    assert(field(backgroundOffset) == (language && JangaFXNativeMenu::enabled.load() ? 0xff74532du : 0));
    const RECT box{100 + buttons*100, 10, 92, 28};
    std::memcpy(ui.data()+(legacyABI ? 0xa28 : 0x10c0), &box, sizeof(box));
    ++buttons;
    return language && clicked ? 1 : 0;
}
unsigned buttonLegacy(void*, const String* text, const String* icon, bool flag, uintptr_t flags, void* context) {
    return button(text, icon, flag, flags, context);
}
unsigned buttonModern(void*, const String* text, const String* icon, bool flag,
                      const String* secondary, uintptr_t flags, void* context) {
    assert(secondary && !secondary->data && !secondary->size);
    return button(text, icon, flag, flags, context);
}
}
int main() {
    const String help{"Help",4}, file{"File",4};
    for (bool old : {true, false}) {
        legacyABI = JangaFXNativeMenu::legacy = old;
        JangaFXNativeMenu::original = nativeMenu;
        JangaFXNativeMenu::nativeRow = old ? reinterpret_cast<void*>(rowLegacy) : reinterpret_cast<void*>(rowModern);
        JangaFXNativeMenu::nativeMeasure = old ? reinterpret_cast<void*>(measureLegacy) : reinterpret_cast<void*>(measureModern);
        JangaFXNativeMenu::nativeButton = old ? reinterpret_cast<void*>(buttonLegacy) : reinterpret_cast<void*>(buttonModern);
        field(old ? 0x320 : 0x330) = 6;
        const auto text = old ? 0x388 : 0x398, background = old ? 0x3e4 : 0x3f4;
        field(text) = 0xff101010; field(background) = 0xff303030;
        auto* anchor = ui.data() + (old ? 0xa20 : 0x10b8);
        std::array<unsigned char,24> saved{};
        std::memcpy(saved.data(), anchor, saved.size());
        JangaFXNativeMenu::enabled.store(true);
        buttons = rows = 0; clicked = false;
        JangaFXNativeMenu::hook(ui.data(), expectedNavigation, &file, expectedContext);
        assert(buttons == 0);
        JangaFXNativeMenu::hook(ui.data(), expectedNavigation, &help, expectedContext);
        assert(buttons == 2 && rows == 2 && JangaFXNativeMenu::enabled.load());
        assert(field(text) == 0xff101010 && field(background) == 0xff303030);
        assert(std::memcmp(saved.data(), anchor, saved.size()) == 0);
        assert(JangaFXMenuControls::language.left == 100 && JangaFXMenuControls::language.right == 192);
        assert(JangaFXMenuControls::author.left == 200 && JangaFXMenuControls::author.right == 292);
        clicked = true; buttons = 0;
        JangaFXNativeMenu::hook(ui.data(), expectedNavigation, &help, expectedContext);
        assert(!JangaFXNativeMenu::enabled.load());
        buttons = 0;
        JangaFXNativeMenu::hook(ui.data(), expectedNavigation, &help, expectedContext);
        assert(JangaFXNativeMenu::enabled.load());
        assert(!JangaFXNativeMenu::inserting);
    }
    assert(menuCalls == 8);
    std::cout << "PASS: both native menu ABIs, button clicks, active color, Help anchor and style restoration\n";
}
