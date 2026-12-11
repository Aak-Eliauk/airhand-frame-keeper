#include "privacy.h"
#include <commdlg.h>
#include <dwmapi.h>
#include <filesystem>
#include <wtsapi32.h>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "dwmapi.lib")

namespace {
constexpr wchar_t coverClass[] = L"AirHandFrameKeeper.PrivacyScreen";
constexpr wchar_t imageKey[] = L"image_utf8_hex";
constexpr DWORD previewMs = 5000;
thread_local PrivacyScreen* watching{};

bool supportsCaptureExclusion() {
    // Prior to build 19041 this flag behaves like WDA_MONITOR and may leave a black rectangle in the capture.
    using VersionFn = LONG (WINAPI*)(OSVERSIONINFOW*);
    auto version = reinterpret_cast<VersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW v{sizeof v};
    return version && version(&v) == 0 && (v.dwMajorVersion > 10 || (v.dwMajorVersion == 10 && v.dwBuildNumber >= 19041));
}

// The other preferences can live in a legacy ANSI INI. An ASCII value preserves Unicode filenames in both encodings.
std::wstring readPath(const std::wstring& ini) {
    std::vector<wchar_t> encoded(32768);
    const DWORD n = GetPrivateProfileStringW(L"privacy", imageKey, L"", encoded.data(),
                                              static_cast<DWORD>(encoded.size()), ini.c_str());
    if (!n || n % 2 || n == encoded.size() - 1) return {};
    auto digit = [](wchar_t c) { return c >= L'0' && c <= L'9' ? int(c - L'0') :
                                         c >= L'a' && c <= L'f' ? int(c - L'a' + 10) : -1; };
    std::string utf8;
    utf8.reserve(n / 2);
    for (DWORD i = 0; i < n; i += 2) {
        const auto a = digit(encoded[i]), b = digit(encoded[i + 1]);
        if (a < 0 || b < 0 || (a == 0 && b == 0)) return {};
        utf8.push_back(static_cast<char>(a * 16 + b));
    }
    try { return std::wstring(winrt::to_hstring(utf8)); }
    catch (const winrt::hresult_error&) { return {}; }
}
bool writePath(const std::wstring& ini, const std::wstring& path) {
    if (path.empty()) return WritePrivateProfileStringW(L"privacy", imageKey, nullptr, ini.c_str()) != FALSE;
    try {
        auto utf8 = winrt::to_string(path);
        if (utf8.size() > 16382) return false;
        constexpr wchar_t digits[] = L"0123456789abcdef";
        std::wstring encoded;
        encoded.reserve(utf8.size() * 2);
        for (unsigned char b : utf8) { encoded += digits[b >> 4]; encoded += digits[b & 15]; }
        return WritePrivateProfileStringW(L"privacy", imageKey, encoded.c_str(), ini.c_str()) != FALSE;
    } catch (const winrt::hresult_error&) { return false; }
}
void destroyCovers(std::vector<HWND>& windows) {
    for (auto w : windows) DestroyWindow(w);
    windows.clear();
}
}

PrivacyScreen::PrivacyScreen(std::wstring iniPath, Closed closed) : ini(std::move(iniPath)), path(readPath(ini)),
    onClosed(std::move(closed)),
    preventInput(GetPrivateProfileIntW(L"privacy", L"guard_local_input", 1, ini.c_str()) != 0),
    preferHiddenCursor(GetPrivateProfileIntW(L"privacy", L"hide_cursor", 0, ini.c_str()) != 0) {}
PrivacyScreen::~PrivacyScreen() { stop(); }

void PrivacyScreen::prepareThumbnail() {
    if (triedThumbnail) return;
    if (!path.empty()) thumbImage = loadPrivacyImage(path, 256);
    triedThumbnail = true;
}
std::wstring PrivacyScreen::imageName() const {
    return path.empty() ? L"默认纯黑" : std::filesystem::path(path).filename().wstring();
}
void PrivacyScreen::setGuardLocalInput(bool on, std::wstring& message) {
    if (mode != PrivacyState::Off) return;
    preventInput = on;
    if (!WritePrivateProfileStringW(L"privacy", L"guard_local_input", on ? L"1" : L"0", ini.c_str()))
        message = L"本次设置已生效，无法保存到当前目录";
    else message = on ? L"屏保期间忽略本机键鼠，本机 Ctrl+Esc 可退出" : L"屏保期间允许本机键鼠，本机 Ctrl+Esc 可退出";
}
void PrivacyScreen::setHideCursor(bool hide, std::wstring& message) {
    if (mode != PrivacyState::Off && !guard.setCursorHidden(hide)) {
        message = hide ? L"Windows 未能隐藏鼠标指针，屏保仍然开启" : L"Windows 未能恢复鼠标指针，请重试";
        return;
    }
    preferHiddenCursor = hide;
    if (!WritePrivateProfileStringW(L"privacy", L"hide_cursor", hide ? L"1" : L"0", ini.c_str()))
        message = L"本次设置已生效，无法保存到当前目录";
    else message = hide ? L"屏保期间隐藏系统指针，可能影响控制端指针" : L"屏保期间保留应用原有的鼠标指针";
}
bool PrivacyScreen::pick(HWND parent, std::wstring& message) {
    std::vector<wchar_t> file(32768);
    OPENFILENAMEW dlg{sizeof dlg};
    dlg.hwndOwner = parent;
    dlg.lpstrFilter = L"本地图片 (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0\0";
    dlg.lpstrTitle = L"选择隐私屏保图片";
    dlg.lpstrFile = file.data();
    dlg.nMaxFile = static_cast<DWORD>(file.size());
    dlg.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                OFN_HIDEREADONLY | OFN_DONTADDTORECENT;
    if (GetOpenFileNameW(&dlg)) return selectImage(file.data(), message);
    if (CommDlgExtendedError()) message = L"无法打开图片选择窗口，请重试";
    return false;
}
bool PrivacyScreen::selectImage(const std::wstring& file, std::wstring& message) {
    auto thumb = file.empty() ? nullptr : loadPrivacyImage(file, 256);
    if (!file.empty() && !thumb) {
        message = L"无法读取图片，请选择本机有效的 JPG 或 PNG";
        return false;
    }
    std::shared_ptr<const PrivacyImage> replacement;
    if (mode != PrivacyState::Off && !file.empty()) {
        replacement = loadPrivacyImage(file, 4096);
        if (!replacement) { message = L"无法载入新图片，已保留原屏保"; return false; }
    }
    path = file;
    thumbImage = std::move(thumb);
    triedThumbnail = true;
    screenImage = std::move(replacement);
    for (auto w : covers) InvalidateRect(w, nullptr, FALSE);
    message = writePath(ini, path) ? L"已选择屏保图片" : L"选图已生效，当前目录无法保存此路径";
    return true;
}

bool PrivacyScreen::start(HWND target, PrivacyState requested, const std::vector<Display>& screens,
                          const HostView& host, uint64_t observation, std::wstring& message) {
    if (mode != PrivacyState::Off || !target || requested == PrivacyState::Off) return false;
    if (requested == PrivacyState::Session && (host.desktops <= 0 || !host.desktopPeriod)) {
        message = L"有 AirHand 桌面连接时可开启隐私屏保";
        return false;
    }
    if (!supportsCaptureExclusion()) { message = L"图片屏保需要 Windows 10 2004 或更高版本"; return false; }
    auto image = path.empty() ? nullptr : loadPrivacyImage(path, 4096);
    if (!path.empty() && !image) { message = L"屏保图片无法读取，请重新选图或使用默认图"; return false; }
    owner = target;
    // The physical Ctrl+Esc chord is handled by the guard. Keep the previous remote shortcut when it is free.
    hotkey = RegisterHotKey(target, escapeId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F11) != FALSE;
    notifications = WTSRegisterSessionNotification(owner, NOTIFY_FOR_THIS_SESSION) != FALSE;
    screenImage = std::move(image);
    if (!guard.start(owner, preventInput)) {
        stop(); message = L"无法启用屏保的键鼠保护，已恢复桌面"; return false;
    }
    if (!arrange(screens, message)) { stop(); return false; }
    if (!SetTimer(owner, presentationTimer, 350, nullptr)) {
        stop(); message = L"无法监测屏保窗口，已恢复桌面"; return false;
    }
    watching = this;
    auto observe = [](DWORD first, DWORD last) {
        return SetWinEventHook(first, last, nullptr, windowEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    };
    windowEvents = observe(EVENT_OBJECT_SHOW, EVENT_OBJECT_REORDER);
    foregroundEvents = observe(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND);
    uncloakEvents = observe(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED);
    if (requested == PrivacyState::Preview) {
        deadline = GetTickCount64() + previewMs;
        if (!SetTimer(owner, previewTimer, previewMs, nullptr)) {
            stop(); message = L"无法设置试显倒计时，已退出"; return false;
        }
    }
    mode = requested;
    period = host.desktops > 0 ? host.desktopPeriod : 0;
    observedAtStart = observation;
    message = requested == PrivacyState::Preview ? L"正在试显 5 秒 · 被控端 Ctrl+Esc 提前退出" :
                                                  L"隐私屏保已开启 · 被控端 Ctrl+Esc 退出";
    if (preferHiddenCursor && !guard.setCursorHidden(true))
        message = L"屏保已开启，Windows 未能隐藏鼠标指针";
    return true;
}
void PrivacyScreen::sessionChanged(const HostView& host, uint64_t observation) {
    if (mode == PrivacyState::Off) return;
    if (observation != observedAtStart || (period && (host.desktops <= 0 || host.desktopPeriod != period))) {
        stop(host.desktops == 0 ? L"最后一个桌面控制端已断开" :
             host.desktops < 0 ? L"远控会话状态暂时不可用" : L"远控会话状态已变化");
    } else if (!period && host.desktops > 0) {
        period = host.desktopPeriod;
    }
}
bool PrivacyScreen::expirePreview() {
    if (mode != PrivacyState::Preview || GetTickCount64() < deadline) return false;
    stop(L"5 秒试显已结束");
    return true;
}
void PrivacyScreen::localShortcut(UINT key, DWORD guardPid) {
    if (mode == PrivacyState::Off || !guardPid || guardPid != guard.processId()) return;
    if (key == VK_ESCAPE) stop(L"被控端使用了 Ctrl+Esc");
    else if (key == VK_F11) stop(L"被控端使用了 Ctrl+Alt+F11");
}
void PrivacyScreen::stop(const wchar_t* reason) {
    const bool wasActive = mode != PrivacyState::Off;
    mode = PrivacyState::Off;
    if (watching == this) watching = nullptr;
    for (auto hook : {windowEvents, foregroundEvents, uncloakEvents}) if (hook) UnhookWinEvent(hook);
    windowEvents = foregroundEvents = uncloakEvents = nullptr;
    stackQueued = false;
    lastStackCheck = 0;
    guard.stop();
    destroyCovers(covers);
    if (owner) {
        KillTimer(owner, previewTimer);
        KillTimer(owner, presentationTimer);
        KillTimer(owner, settleTimer);
        if (notifications) WTSUnRegisterSessionNotification(owner);
        if (hotkey) UnregisterHotKey(owner, escapeId);
    }
    hotkey = notifications = false;
    screenImage.reset();
    owner = nullptr;
    period = observedAtStart = deadline = 0;
    if (wasActive && reason && onClosed) onClosed(reason);
}
void CALLBACK PrivacyScreen::windowEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    auto self = watching;
    if (!self || self->stackQueued || !window || child != CHILDID_SELF) return;
    if (event != EVENT_SYSTEM_FOREGROUND && object != OBJID_WINDOW &&
        !(event == EVENT_OBJECT_REORDER && object == OBJID_CLIENT)) return;
    if (std::find(self->covers.begin(), self->covers.end(), window) != self->covers.end()) return;
    if (GetTickCount64() - self->lastStackCheck < 25) {
        self->stackQueued = SetTimer(self->owner, settleTimer, 25, nullptr) != 0;
    } else self->stackQueued = PostMessageW(self->owner, presentationMsg, 0, 0) != FALSE;
}
bool PrivacyScreen::checkPresentation(std::wstring& message) {
    stackQueued = false;
    if (mode == PrivacyState::Off) return true;
    KillTimer(owner, settleTimer);
    if (!guard.running()) {
        message = L"屏保保护已结束，已恢复桌面";
        if (auto key = guard.exitKey()) localShortcut(key, guard.processId());
        else stop(L"键鼠保护进程已结束");
        return false;
    }
    lastStackCheck = GetTickCount64();
    for (auto cover : covers) {
        RECT area{};
        if (!GetWindowRect(cover, &area)) continue;
        for (auto above = GetWindow(cover, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
            if (!IsWindowVisible(above) || IsIconic(above) ||
                std::find(covers.begin(), covers.end(), above) != covers.end()) continue;
            RECT bounds{}, overlap{};
            if (!GetWindowRect(above, &bounds) || !IntersectRect(&overlap, &area, &bounds)) continue;
            DWORD cloaked{};
            if (SUCCEEDED(DwmGetWindowAttribute(above, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked) continue;
            SetWindowPos(cover, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            break;
        }
    }
    return true;
}
bool PrivacyScreen::displaysChanged(const std::vector<Display>& screens, std::wstring& message) {
    if (mode == PrivacyState::Off || arrange(screens, message)) return true;
    stop(L"活动显示器配置已变化");
    return false;
}
bool PrivacyScreen::arrange(const std::vector<Display>& screens, std::wstring& message) {
    std::vector<RECT> areas;
    for (const auto& d : screens) {
        if (!IsRectEmpty(&d.bounds) && std::none_of(areas.begin(), areas.end(),
                [&](const RECT& r) { return EqualRect(&r, &d.bounds); })) areas.push_back(d.bounds);
    }
    if (areas.empty()) { message = L"没有可覆盖的活动显示器，屏保已关闭"; return false; }
    auto sameArea = [](HWND w, const RECT& r) { RECT current{}; return GetWindowRect(w, &current) && EqualRect(&current, &r); };
    if (areas.size() == covers.size() && std::equal(covers.begin(), covers.end(), areas.begin(), sameArea)) return true;
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = coverClass;
    cls.lpfnWndProc = proc;
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        message = L"Windows 无法创建屏保窗口"; return false;
    }
    std::vector<HWND> next;
    next.reserve(areas.size());
    for (const auto& r : areas) {
        auto w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            coverClass, L"AirHand Frame Keeper 隐私屏保", WS_POPUP, r.left, r.top, r.right - r.left, r.bottom - r.top,
            owner, nullptr, cls.hInstance, this);
        if (w) next.push_back(w);
        DWORD affinity{};
        if (!w || !SetLayeredWindowAttributes(w, 0, 255, LWA_ALPHA) ||
            !SetWindowDisplayAffinity(w, WDA_EXCLUDEFROMCAPTURE) || !GetWindowDisplayAffinity(w, &affinity) ||
            affinity != WDA_EXCLUDEFROMCAPTURE) {
            destroyCovers(next);
            message = L"Windows 未能排除屏保窗口的采集，屏保已关闭";
            return false;
        }
    }
    for (size_t i = 0; i < next.size(); ++i) {
        const auto& r = areas[i];
        if (!SetWindowPos(next[i], HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                          SWP_NOACTIVATE | SWP_SHOWWINDOW) || !sameArea(next[i], r)) {
            destroyCovers(next);
            message = L"未能覆盖所有活动显示器，屏保已关闭";
            return false;
        }
        UpdateWindow(next[i]);
    }
    covers.swap(next);
    destroyCovers(next);
    return true;
}
LRESULT CALLBACK PrivacyScreen::proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<PrivacyScreen*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    switch (msg) {
    case WM_NCCREATE:
        self = static_cast<PrivacyScreen*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        break;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    case WM_CLOSE:
        if (self && self->owner) PostMessageW(self->owner, WM_HOTKEY, escapeId, 0);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(w, &ps);
        RECT r{};
        GetClientRect(w, &r);
        drawPrivacyImage(dc, r, self ? self->screenImage.get() : nullptr, false);
        EndPaint(w, &ps);
        return 0;
    }
    }
    return DefWindowProcW(w, msg, wp, lp);
}
