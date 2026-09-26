#pragma once
#include "wrapped_display.h"
#include <cstring>

namespace EmberGenChinese {
// Verified 1.2.12 display-parser ABI. This instance belongs to UI rendering,
// not to the node/project source string. Returned fragments reference stable
// dictionary bytes, so input length, cursor and style must move together.
template<class Parse>
void parseTranslatedDisplay(void* displayParser, const std::string& translation, Parse parse) {
    alignas(16) unsigned char local[0x50];
    std::memcpy(local, displayParser, sizeof(local));
    const DisplayString input{translation.data(), static_cast<intptr_t>(translation.size())};
    std::memcpy(local + 0x28, &input, sizeof(input));
    parse(local);
    // Copy all presentation state. Leaving the old English input/length and a
    // zero cursor behind makes continuation inconsistent with the fragments.
    std::memcpy(displayParser, local, sizeof(local));
}
} // namespace EmberGenChinese
