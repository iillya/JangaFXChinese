#pragma once
#include <windows.h>
#include <initializer_list>
#include "../../EmberGen/source/third_party/detours/detours.h"

namespace JangaFXHooks {
struct Binding { PVOID* original; PVOID replacement; };
template<class Function>
Binding bind(Function& nativeEntry, Function replacement) noexcept {
    return {reinterpret_cast<PVOID*>(&nativeEntry), reinterpret_cast<PVOID>(replacement)};
}
struct NativeTransactions {
    static LONG begin() noexcept { return DetourTransactionBegin(); }
    static LONG update() noexcept { return DetourUpdateThread(GetCurrentThread()); }
    static LONG attach(const Binding& hook) noexcept { return DetourAttach(hook.original, hook.replacement); }
    static LONG commit() noexcept { return DetourTransactionCommit(); }
    static void abort() noexcept { DetourTransactionAbort(); }
};
// Never abort a transaction whose Begin failed: it may belong to another DLL.
// Detours closes its own transaction on Commit, including failed commits.
template<class Transactions = NativeTransactions>
LONG install(std::initializer_list<Binding> hooks) noexcept {
    LONG status = Transactions::begin();
    if (status != NO_ERROR) return status;
    status = Transactions::update();
    for (const auto& hook : hooks) {
        if (status != NO_ERROR) break;
        status = Transactions::attach(hook);
    }
    if (status == NO_ERROR) return Transactions::commit();
    Transactions::abort();
    return status;
}
} // namespace JangaFXHooks
