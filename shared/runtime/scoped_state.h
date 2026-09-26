#pragma once

namespace JangaFXState {
class ScopedFlag {
    bool& value;
    const bool previous;
public:
    explicit ScopedFlag(bool& target, bool next = true) noexcept
        : value(target), previous(target) { value = next; }
    ~ScopedFlag() noexcept { value = previous; }
    ScopedFlag(const ScopedFlag&) = delete;
    ScopedFlag& operator=(const ScopedFlag&) = delete;
};
template<class Value>
class ScopedRestore {
    Value& value;
    const Value previous;
public:
    explicit ScopedRestore(Value& target) noexcept : value(target), previous(target) {}
    ~ScopedRestore() noexcept { value = previous; }
    ScopedRestore(const ScopedRestore&) = delete;
    ScopedRestore& operator=(const ScopedRestore&) = delete;
};
} // namespace JangaFXState
