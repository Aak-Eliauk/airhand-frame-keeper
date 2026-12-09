#include "keeper.h"
#include "lifecycle.h"
#include <cwctype>

namespace fs = std::filesystem;
namespace {
constexpr auto fileName = L"AirHandFrameKeeper.exe";
constexpr auto arp = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\AirHandFrameKeeper";
constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto approved = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr auto startupName = L"AirHandFrameKeeper";

bool sameFile(const fs::path& a, const fs::path& b) {
    std::error_code err;
    return fs::equivalent(a, b, err);
}

void importPixelPreferences(fs::path oldExe, fs::path newExe) {
    const auto src = oldExe.replace_extension(L".ini");
    const auto dst = newExe.replace_extension(L".ini");
    if (GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    const int size = GetPrivateProfileIntW(L"pixel", L"size", 0, src.c_str());
    const int fps = GetPrivateProfileIntW(L"pixel", L"fps", 0, src.c_str());
    if (validSize(size)) WritePrivateProfileStringW(L"pixel", L"size", std::to_wstring(size).c_str(), dst.c_str());
    if (validFps(fps)) WritePrivateProfileStringW(L"pixel", L"fps", std::to_wstring(fps).c_str(), dst.c_str());
    wchar_t value[64]{};
    GetPrivateProfileStringW(L"pixel", L"display", L"", value, ARRAYSIZE(value), src.c_str());
    const std::wstring name(value);
    const std::wstring prefix = LR"(\\.\DISPLAY)";
    if (name.starts_with(prefix) && name.size() > prefix.size() &&
        std::all_of(name.begin() + prefix.size(), name.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; }))
        WritePrivateProfileStringW(L"pixel", L"display", name.c_str(), dst.c_str());
}

enum class Closing { ThisCopy, Adopt };
int closeKeeper(const fs::path& target, Closing mode) {
    const HWND tray = FindWindowW(L"AirHandFrameKeeper.Tray", L"AirHand Frame Keeper");
    if (!tray) return 0;
    DWORD pid{};
    if (!GetWindowThreadProcessId(tray, &pid) || !pid) return 6;
    winrt::handle process{OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)};
    if (!process) return GetLastError() == ERROR_INVALID_PARAMETER ? 0 : 6;
    wchar_t image[32768]{};
    DWORD chars = ARRAYSIZE(image);
    if (!QueryFullProcessImageNameW(process.get(), 0, image, &chars)) return 6;
    const fs::path running(image);
    const bool same = sameFile(target, running);
    if (mode == Closing::ThisCopy && !same) return 0;
    if (_wcsicmp(running.filename().c_str(), fileName) != 0) return 6;
    // Only a Keeper instance speaking the tray's status interface is eligible.
    DWORD_PTR size{};
    if (!SendMessageTimeoutW(tray, WM_APP + 4, 3, 0, SMTO_ABORTIFHUNG, 1500, &size) ||
        !validSize(static_cast<int>(size))) return 6;
    DWORD still{};
    if (!GetWindowThreadProcessId(tray, &still) || still != pid) return 6;
    if (!PostMessageW(tray, WM_CLOSE, 0, 0) ||
        WaitForSingleObject(process.get(), 30000) != WAIT_OBJECT_0) return 6;
    if (mode == Closing::Adopt && !same) importPixelPreferences(running, target);
    return 10;
}
}

fs::path keeperExecutable() {
    wchar_t path[32768]{};
    const auto n = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!n || n == ARRAYSIZE(path)) winrt::throw_last_error();
    return path;
}
bool installedHere() {
    wchar_t dir[32768]{};
    DWORD bytes = sizeof dir;
    if (RegGetValueW(HKEY_CURRENT_USER, arp, L"InstallLocation", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                     nullptr, dir, &bytes) != ERROR_SUCCESS) return false;
    return sameFile(fs::path(dir) / fileName, keeperExecutable());
}
int prepareUpgrade() {
    return closeKeeper(keeperExecutable().parent_path() / fileName, Closing::ThisCopy);
}
int closeInstalledKeeper() {
    int r = closeKeeper(keeperExecutable(), Closing::ThisCopy);
    return r == 10 ? 0 : r;
}
int adoptPortableKeeper() {
    int r = closeKeeper(keeperExecutable(), Closing::Adopt);
    return r == 10 ? 0 : r;
}

bool loginStartup() {
    wchar_t value[32768]{};
    DWORD bytes = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, runKey, startupName, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                     nullptr, value, &bytes) != ERROR_SUCCESS) return false;
    const auto command = L"\"" + keeperExecutable().wstring() + L"\" --background";
    if (_wcsicmp(value, command.c_str()) != 0) return false;
    BYTE state[32]{};
    bytes = sizeof state;
    const auto r = RegGetValueW(HKEY_CURRENT_USER, approved, startupName,
        RRF_RT_REG_BINARY | RRF_SUBKEY_WOW6464KEY, nullptr, state, &bytes);
    return r == ERROR_FILE_NOT_FOUND || (r == ERROR_SUCCESS && bytes && !(state[0] & 1));
}
bool setLoginStartup(bool enable) {
    if (!installedHere()) return false;
    HKEY run{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, runKey, 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY,
                        nullptr, &run, nullptr) != ERROR_SUCCESS) return false;
    auto command = L"\"" + keeperExecutable().wstring() + L"\" --background";
    auto r = enable ? RegSetValueExW(run, startupName, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(command.c_str()), static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)))
        : RegDeleteValueW(run, startupName);
    RegCloseKey(run);
    if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) return false;
    // Reset only our own Task Manager override when the user explicitly changes it.
    r = RegDeleteKeyValueW(HKEY_CURRENT_USER, approved, startupName);
    return (r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND) && loginStartup() == enable;
}
fs::path updateCache() {
    return keeperExecutable().parent_path() / L"AirHandFrameKeeper.update.exe";
}
bool cleanUpdateCache() {
    if (!installedHere()) return true;
    return DeleteFileW(updateCache().c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
}
