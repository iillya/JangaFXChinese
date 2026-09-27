#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../runtime/hook_transaction.h"
#include "../runtime/dictionary_loader.h"
#include "../runtime/scoped_state.h"
#include "../runtime/launcher_support.h"
#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {
struct Transactions {
    inline static LONG beginStatus = 0, updateStatus = 0, attachStatus = 0, commitStatus = 0;
    inline static unsigned updates = 0, attaches = 0, commits = 0, aborts = 0;
    static void reset() { beginStatus = updateStatus = attachStatus = commitStatus = 0;
                         updates = attaches = commits = aborts = 0; }
    static LONG begin() { return beginStatus; }
    static LONG update() { ++updates; return updateStatus; }
    static LONG attach(const JangaFXHooks::Binding&) { ++attaches; return attachStatus; }
    static LONG commit() { ++commits; return commitStatus; }
    static void abort() { ++aborts; }
};
void original() {}
void replacement() {}

struct WaitProbe { HANDLE ready, failed; unsigned signal; DWORD code; };
DWORD WINAPI signalStartup(void* pointer) {
    const auto& probe = *static_cast<WaitProbe*>(pointer);
    if (probe.signal == 1) SetEvent(probe.ready);
    if (probe.signal == 2) SetEvent(probe.failed);
    return probe.code;
}
void startupWaits() {
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE failed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, GetCurrentProcessId());
    assert(ready && failed && process);
    const auto module = JangaFXPaths::moduleFilename(GetModuleHandleW(L"kernel32.dll"));
    assert(JangaFXLauncher::modulePresent(GetCurrentProcessId(), module));
    for (const auto probe : {WaitProbe{ready,failed,1,0}, WaitProbe{ready,failed,2,1}, WaitProbe{ready,failed,0,1}}) {
        ResetEvent(ready); ResetEvent(failed);
        auto context = probe;
        HANDLE thread = CreateThread(nullptr,0,signalStartup,&context,0,nullptr);
        assert(thread);
        assert(WaitForSingleObject(thread,2000) == WAIT_OBJECT_0);
        const auto result = JangaFXLauncher::waitForHook(process,GetCurrentProcessId(),thread,ready,failed,module,25);
        assert(result.remoteWait == WAIT_OBJECT_0);
        if (probe.signal == 1) assert(result.ready() && result.loadResult == 0);
        if (probe.signal == 2) assert(result.readyWait == WAIT_OBJECT_0+1 && !result.ready());
        if (!probe.signal) assert(result.readyWait == WAIT_TIMEOUT && !result.ready());
        CloseHandle(thread);
    }
    ResetEvent(ready); ResetEvent(failed);
    WaitProbe context{ready,failed,1,0};
    HANDLE thread = CreateThread(nullptr,0,signalStartup,&context,0,nullptr);
    assert(thread);
    assert(WaitForSingleObject(thread,2000) == WAIT_OBJECT_0);
    const auto missing = JangaFXLauncher::waitForHook(process,GetCurrentProcessId(),thread,ready,failed,L"not-loaded-test.dll",25);
    assert(!missing.ready() && missing.readyWait == WAIT_FAILED);
    CloseHandle(thread); CloseHandle(ready); CloseHandle(failed); CloseHandle(process);
    std::cout << "PASS: shared startup deadline, verified module with zero low DWORD, missing DLL, explicit failure and timeout\n";
}

void transactions() {
    auto* function = original;
    const auto hook = JangaFXHooks::bind(function, replacement);
    Transactions::reset();
    Transactions::beginStatus = ERROR_INVALID_OPERATION;
    assert(JangaFXHooks::install<Transactions>({hook}) == ERROR_INVALID_OPERATION);
    assert(!Transactions::aborts && !Transactions::updates && !Transactions::attaches);
    Transactions::reset();
    Transactions::updateStatus = ERROR_INVALID_HANDLE;
    assert(JangaFXHooks::install<Transactions>({hook}) == ERROR_INVALID_HANDLE);
    assert(Transactions::aborts == 1 && !Transactions::attaches && !Transactions::commits);
    Transactions::reset();
    Transactions::attachStatus = ERROR_INVALID_BLOCK;
    assert(JangaFXHooks::install<Transactions>({hook, hook}) == ERROR_INVALID_BLOCK);
    assert(Transactions::attaches == 1 && Transactions::aborts == 1 && !Transactions::commits);
    Transactions::reset();
    Transactions::commitStatus = ERROR_INVALID_DATA;
    assert(JangaFXHooks::install<Transactions>({hook}) == ERROR_INVALID_DATA);
    assert(Transactions::commits == 1 && !Transactions::aborts);
    Transactions::reset();
    assert(JangaFXHooks::install<Transactions>({hook, hook}) == NO_ERROR);
    assert(Transactions::attaches == 2 && Transactions::commits == 1 && !Transactions::aborts);
    std::cout << "PASS: transaction ownership, failure rollback and single commit\n";
}

void states() {
    bool flag = false;
    unsigned color = 123;
    try {
        JangaFXState::ScopedFlag outer(flag);
        JangaFXState::ScopedRestore<unsigned> restore(color);
        color = 456;
        {
            JangaFXState::ScopedFlag inner(flag, false);
            assert(!flag);
        }
        assert(flag);
        throw std::runtime_error("native error");
    } catch (const std::runtime_error&) {}
    assert(!flag && color == 123);
    std::cout << "PASS: nested state and color restoration on native exceptions\n";
}

void dictionaries() {
    const auto folder = std::filesystem::temp_directory_path() /
        (L"JangaFXDictionaryTest-" + std::to_wstring(GetCurrentProcessId()));
    assert(!std::filesystem::exists(folder));
    std::filesystem::create_directory(folder);
    std::ofstream(folder / "a_zh.json") << R"({"translations":{"Shape":"first","Help":"retained"}})";
    std::ofstream(folder / "b_zh.json") << R"({"translations":{"Shape":"second","Help":""}})";
    std::ofstream(folder / "c_zh.json") << R"({"translations":{"Shape":"incomplete"},)";
    std::ofstream(folder / "custom_ZH.JSON") << R"({"translations":{"Custom":"retained uppercase filename"}})";
    std::ofstream(folder / "ignore.candidate.json") << R"({"translations":{"Shape":"candidate"}})";
    std::filesystem::create_directory(folder / "directory_zh.json");
    const auto result = JangaFXDictionary::load(folder);
    assert(result.directoryAvailable && result.loaded == 3 && result.rejected == 1);
    assert(result.document.translations.at("Custom") == "retained uppercase filename");
    assert(result.document.translations.at("Shape") == "second");
    assert(result.document.translations.at("Help") == "retained");
    assert(!JangaFXDictionary::load(folder / "missing").directoryAvailable);
    for (const auto* name : {"a_zh.json", "b_zh.json", "c_zh.json", "custom_ZH.JSON", "ignore.candidate.json"})
        assert(std::filesystem::remove(folder / name));
    assert(std::filesystem::remove(folder / "directory_zh.json"));
    assert(std::filesystem::remove(folder));
    std::cout << "PASS: all _zh dictionaries, deterministic overrides, blank preservation and malformed isolation\n";
}
} // namespace
int main() { transactions(); states(); dictionaries(); startupWaits(); }
