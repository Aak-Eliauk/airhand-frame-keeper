#include "keeper.h"
#include "lifecycle.h"
#include "update_ui.h"
#include <commdlg.h>
#include <memory>

namespace {
constexpr auto caption = L"AirHand Frame Keeper · 更新";
void info(HWND w, const wchar_t* text, bool error = false) {
    MessageBoxW(w, text, caption, MB_OK | (error ? MB_ICONWARNING : MB_ICONINFORMATION));
}
bool saveNew(const std::filesystem::path& path, const std::string& bytes) {
    const auto raw = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (raw == INVALID_HANDLE_VALUE) return false;
    winrt::handle out{raw};
    DWORD n{};
    if (WriteFile(out.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr) &&
        n == bytes.size() && FlushFileBuffers(out.get())) return true;
    out.close();
    DeleteFileW(path.c_str());
    return false;
}
bool install(const std::string& bytes) {
    if (!installedHere() || !cleanUpdateCache()) return false;
    const auto file = updateCache();
    if (!saveNew(file, bytes)) return false;
    // Recheck the exact on-disk file and keep a read handle denying writes/deletes
    // until CreateProcess has opened the verified image.
    bool launched = false;
    const auto raw = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (raw != INVALID_HANDLE_VALUE) {
        winrt::handle locked{raw};
        LARGE_INTEGER size{};
        char buffer[16384];
        size_t offset = 0;
        while (offset < bytes.size()) {
            DWORD read{};
            if (!ReadFile(raw, buffer, sizeof buffer, &read, nullptr) || !read ||
                read > bytes.size() - offset || memcmp(buffer, bytes.data() + offset, read)) break;
            offset += read;
        }
        if (offset == bytes.size() && GetFileSizeEx(raw, &size) && size.QuadPart == static_cast<LONGLONG>(offset)) {
            auto command = L"\"" + file.wstring() + L"\" /S";
            STARTUPINFOW start{sizeof start};
            PROCESS_INFORMATION process{};
            launched = CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                nullptr, file.parent_path().c_str(), &start, &process) != FALSE;
            if (launched) { CloseHandle(process.hThread); CloseHandle(process.hProcess); }
        }
    }
    if (!launched) cleanUpdateCache();
    return launched;
}
}

UpdateUI::~UpdateUI() {
    cancel = true;
    if (worker.joinable()) worker.join();
}
void UpdateUI::check(HWND window) {
    if (working) return;
    working = true;
    gettingPackage = false;
    portable = !installedHere();
    worker = std::thread([this, window] {
        release = updates::latest(cancel);
        PostMessageW(window, message, 0, 0);
    });
}
void UpdateUI::complete(HWND receiver, HWND window) {
    if (!worker.joinable()) return;
    worker.join();
    if (gettingPackage) {
        auto bytes = std::move(package);
        package.reset();
        if (!bytes) info(window, L"直连和 Windows 系统代理均未取得通过 SHA-256 校验的安装包。可稍后重试或从项目 Releases 下载。", true);
        else if (!portable) {
            if (!install(*bytes)) info(window, L"无法写入或启动经校验的安装包。请从项目 Releases 下载安装。", true);
        } else {
            wchar_t dest[MAX_PATH] = L"AirHandFrameKeeper.exe";
            OPENFILENAMEW dialog{sizeof dialog};
            dialog.hwndOwner = window;
            dialog.lpstrFile = dest;
            dialog.nMaxFile = ARRAYSIZE(dest);
            dialog.lpstrFilter = L"Frame Keeper (*.exe)\0*.exe\0";
            dialog.lpstrTitle = L"保存便携版到新的文件或目录";
            dialog.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetSaveFileNameW(&dialog)) {
                if (saveNew(dest, *bytes)) info(window, L"已保存经校验的便携版。退出旧版后运行新文件即可。");
                else info(window, L"保存失败。请选择有写入权限的位置和未被占用的新文件名。", true);
            }
        }
    } else if (!release) {
        info(window, L"无法通过直连或 Windows 系统代理读取 GitHub 最新稳定版。可稍后重试。", true);
    } else if (!release->newer) {
        const auto text = L"当前 v" + std::wstring(updates::version) + L"，GitHub 最新稳定版 " +
            release->tag + L"。已是最新或更高版本。";
        info(window, text.c_str());
    } else {
        const auto text = L"当前 v" + std::wstring(updates::version) + L"，可更新至 " + release->tag +
            (portable ? L"。下载经校验的便携版并选择保存位置？" : L"。下载、校验并安装？Frame Keeper 会短暂退出并恢复，保留当前设置。");
        if (MessageBoxW(window, text.c_str(), caption, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
            gettingPackage = true;
            worker = std::thread([this, receiver] {
                updates::Access via{};
                package = updates::download(release->tag, portable, cancel, via);
                PostMessageW(receiver, message, 0, 0);
            });
            return;
        }
    }
    working = false;
}
