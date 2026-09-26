#pragma once
#include "windows_paths.h"

namespace JangaFXOptions {
// All adapters use the same default-on switches. Older EmberGen comparison
// scripts retain their explicit overrides when the shared switch is absent.
inline bool enabled(const wchar_t* name, const wchar_t* legacy = nullptr) {
    const auto value = JangaFXPaths::environment(name);
    if (!value.empty()) return value != L"0";
    return !legacy || JangaFXPaths::environment(legacy) != L"0";
}
}
