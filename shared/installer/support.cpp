// JangaFX installation-path, architecture and running-process validation.
// Explicit force-install closes only the selected host/launcher by full path.
// No Qt dependency, process injection or shell execution.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include "install_progress.h"


namespace {
struct Handle {
    HANDLE value;
    explicit Handle(HANDLE v) : value(v) {}
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) noexcept : value(other.value) { other.value = nullptr; }
};

bool fail(const wchar_t* text, wchar_t* out, unsigned capacity) {
    if (out && capacity) wcsncpy_s(out, capacity, text, _TRUNCATE);
    return false;
}

bool regularFile(const std::wstring& path) {
    const DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

bool amd64(const std::wstring& path) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (file.value == INVALID_HANDLE_VALUE) return false;
    IMAGE_DOS_HEADER dos{};
    DWORD count = 0, signature = 0;
    IMAGE_FILE_HEADER pe{};
    LARGE_INTEGER offset{};
    if (!ReadFile(file.value, &dos, sizeof(dos), &count, nullptr) ||
        count != sizeof(dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < sizeof(dos)) return false;
    offset.QuadPart = dos.e_lfanew;
    return SetFilePointerEx(file.value, offset, nullptr, FILE_BEGIN) &&
        ReadFile(file.value, &signature, sizeof(signature), &count, nullptr) && count == sizeof(signature) &&
        signature == IMAGE_NT_SIGNATURE && ReadFile(file.value, &pe, sizeof(pe), &count, nullptr) &&
        count == sizeof(pe) && pe.Machine == IMAGE_FILE_MACHINE_AMD64;
}


bool safePath(const std::wstring& root) {
    // A host directory, not a drive root, UNC share or Win32 device path.
    if (root.size() < 4 || root.size() > 180 || root[1] != L':' || root[2] != L'\\' ||
        !((root[0] >= L'A' && root[0] <= L'Z') || (root[0] >= L'a' && root[0] <= L'z')) ||
        root.find_first_of(L"\"<>|?*") != std::wstring::npos || root.find(L':', 2) != std::wstring::npos) return false;
    std::wstring full(32768, L'\0');
    const DWORD count = GetFullPathNameW(root.c_str(), 32768, full.data(), nullptr);
    if (!count || count >= 32768 || _wcsicmp(full.c_str(), root.c_str()) != 0) return false;
    std::filesystem::path current(root);
    while (!current.empty()) {
        const DWORD attributes = GetFileAttributesW(current.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        const auto parent = current.parent_path();
        if (current == parent) break;
        current = parent;
    }
    return (GetFileAttributesW(root.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool safeTree(const std::filesystem::path& path, unsigned depth, unsigned& count) {
    const DWORD attr = GetFileAttributesW(path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES)
        return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
    if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) || depth > 16 || ++count > 10000) return false;
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) return true;
    std::error_code error;
    std::filesystem::directory_iterator it(path, error), end;
    if (error) return false;
    while (it != end) {
        if (!safeTree(it->path(), depth + 1, count)) return false;
        it.increment(error);
        if (error) return false;
    }
    return true;
}

bool targetProcess(HANDLE process, const std::wstring& root, const std::wstring& product, bool& matches) {
    std::wstring path(32768, L'\0');
    DWORD length = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &length)) return false;
    matches = _wcsicmp(path.c_str(), (root + L"\\" + product + L".exe").c_str()) == 0 ||
        _wcsicmp(path.c_str(), (root + L"\\ChineseLauncher\\" + product + L"ChineseLauncher.exe").c_str()) == 0;
    return true;
}

bool runningTargets(const std::wstring& root, const std::wstring& product,
                    std::vector<Handle>& targets, bool forTermination) {
    const auto host = product + L".exe";
    const auto launcher = product + L"ChineseLauncher.exe";
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (snapshot.value == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W item{};
    item.dwSize = sizeof(item);
    if (!Process32FirstW(snapshot.value, &item)) return false;
    do {
        if (_wcsicmp(item.szExeFile, host.c_str()) != 0 &&
            _wcsicmp(item.szExeFile, launcher.c_str()) != 0) continue;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, item.th32ProcessID));
        if (!process.value) {
            if (GetLastError() == ERROR_INVALID_PARAMETER) continue; // Exited meanwhile.
            return false;
        }
        bool matches = false;
        if (!targetProcess(process.value, root, product, matches)) return false;
        if (!matches) continue;
        if (forTermination) {
            // Re-open with termination rights only after selecting the exact path.
            // Recheck identity on that handle in case the snapshot PID was reused.
            if (item.th32ProcessID == GetCurrentProcessId()) return false;
            Handle writable(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE,
                                        FALSE, item.th32ProcessID));
            if (!writable.value) {
                if (GetLastError() == ERROR_INVALID_PARAMETER) continue;
                return false;
            }
            if (!targetProcess(writable.value, root, product, matches)) return false;
            if (matches) targets.push_back(std::move(writable));
        } else targets.push_back(std::move(process));
    } while (Process32NextW(snapshot.value, &item));
    return GetLastError() == ERROR_NO_MORE_FILES;
}

bool hostStopped(const std::wstring& root, const std::wstring& product) {
    std::vector<Handle> targets;
    return runningTargets(root, product, targets, false) && targets.empty();
}

}

extern "C" __declspec(dllexport) BOOL __stdcall CheckProductTargetEx(
    const wchar_t* directory, const wchar_t* productName, BOOL checkVersion, BOOL checkRunning,
    wchar_t* message, unsigned capacity) {
    if (message && capacity) message[0] = L'\0';
    try {
        const std::wstring root(directory ? directory : L"");
        const std::wstring product(productName ? productName : L"");
        if (product != L"EmberGen" && product != L"GeoGen" && product != L"IlluGen" && product != L"LiquiGen")
            return fail(L"不支持的软件名称，已停止操作。", message, capacity);
        const auto host = product + L".exe";
        if (!safePath(root)) return fail(L"请选择本地、无目录链接的软件目录；路径长度上限为 180 字符。", message, capacity);
        unsigned count = 0;
        if (!safeTree(std::filesystem::path(root) / L"ChineseLauncher", 0, count))
            return fail(L"ChineseLauncher 内含目录链接、不可访问文件或超出检查上限，已停止操作。", message, capacity);
        if (checkVersion) {
            if (!regularFile(root + L"\\" + host.c_str()) || !amd64(root + L"\\" + host.c_str()))
                return fail(L"请选择包含对应 x64 软件程序的软件目录，不要选择 ChineseLauncher 子目录。", message, capacity);
        }
        if (checkRunning && !hostStopped(root, product))
            return fail(L"软件或中文启动器正在运行，或无法确认进程状态。请保存工程并正常退出后重试。", message, capacity);
        return TRUE;
    } catch (...) { return fail(L"目录检查出现异常，未执行安装或卸载。", message, capacity); }
}

// Keep the existing ABI for installed uninstallers and ordinary checks.
extern "C" __declspec(dllexport) BOOL __stdcall CheckProductTarget(
    const wchar_t* directory, const wchar_t* productName, BOOL checkVersion, wchar_t* message, unsigned capacity) {
    return CheckProductTargetEx(directory, productName, checkVersion, TRUE, message, capacity);
}

extern "C" __declspec(dllexport) BOOL __stdcall StopProductProcesses(
    const wchar_t* directory, const wchar_t* productName, DWORD* stopped,
    wchar_t* message, unsigned capacity) {
    if (stopped) *stopped = 0;
    // Force-install never overrides directory, architecture or tree validation.
    if (!CheckProductTargetEx(directory, productName, TRUE, FALSE, message, capacity)) return FALSE;
    try {
        const std::wstring root(directory), product(productName);
        std::vector<Handle> targets;
        if (!runningTargets(root, product, targets, true))
            return fail(L"无法确认目标进程或取得关闭权限，已停止安装。", message, capacity);
        const ULONGLONG deadline = GetTickCount64() + 5000;
        for (const auto& process : targets) {
            if (WaitForSingleObject(process.value, 0) == WAIT_OBJECT_0) continue;
            if (!TerminateProcess(process.value, ERROR_CANCELLED) &&
                WaitForSingleObject(process.value, 0) != WAIT_OBJECT_0)
                return fail(L"无法强制关闭目标软件，已停止安装。", message, capacity);
            if (stopped) ++*stopped;
        }
        for (const auto& process : targets) {
            const auto now = GetTickCount64();
            const DWORD remaining = now < deadline ? static_cast<DWORD>(deadline - now) : 0;
            if (WaitForSingleObject(process.value, remaining) != WAIT_OBJECT_0)
                return fail(L"目标进程尚未退出，未开始替换文件，请稍后重试。", message, capacity);
        }
        if (!hostStopped(root, product))
            return fail(L"目标软件重新启动或进程状态无法确认，已停止安装。", message, capacity);
        return TRUE;
    } catch (...) { return fail(L"关闭目标进程时出现异常，已停止安装。", message, capacity); }
}


extern "C" __declspec(dllexport) BOOL __stdcall CheckTarget(
    const wchar_t* directory, BOOL checkVersion, wchar_t* message, unsigned capacity) {
    return CheckProductTarget(directory, L"EmberGen", checkVersion, message, capacity);
}
