#include "keeper.h"
#include "lifecycle.h"
#include "update_ui.h"
#include <shellapi.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace {
constexpr wchar_t controlClass[] = L"AirHandFrameKeeper.Tray";
constexpr wchar_t title[] = L"AirHand Frame Keeper";
constexpr UINT trayMsg = WM_APP + 1, hostMsg = WM_APP + 2, measuredMsg = WM_APP + 3;
constexpr UINT statusMsg = WM_APP + 4;
constexpr UINT locateMsg = WM_APP + 5;
enum class Mode { Auto, Manual, Paused };
constexpr int sizes[]{1, 4, 8, 16}, rates[]{30, 60, 120};

std::wstring oneDecimal(double n) {
    wchar_t s[48];
    swprintf_s(s, L"%.1f", n);
    return s;
}
std::wstring hexCode(HRESULT hr) {
    wchar_t s[16];
    swprintf_s(s, L"0x%08X", static_cast<unsigned>(hr));
    return s;
}
std::wstring iniPath() {
    return keeperExecutable().replace_extension(L".ini").wstring();
}
HICON monitorIcon(bool active) {
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 16, -16, 1, 32, BI_RGB};
    uint32_t* data{};
    const auto bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&data), nullptr, 0);
    if (!bmp) return nullptr;
    std::fill_n(data, 256, 0u);
    for (int y = 2; y <= 11; ++y) for (int x = 1; x < 15; ++x) {
        const bool border = x == 1 || x == 14 || y == 2 || y == 11;
        data[y * 16 + x] = border ? 0xffd9e5e8 : 0xff233645;
    }
    for (int y = 4; y < 8; ++y) for (int x = 3; x < 7; ++x)
        data[y * 16 + x] = active ? 0xff40dea0 : 0xff95a2ac;
    for (int x = 5; x < 11; ++x) data[13 * 16 + x] = 0xffc0d0d5;
    data[12 * 16 + 7] = data[12 * 16 + 8] = 0xffc0d0d5;
    WORD maskBits[16]{};
    const auto mask = CreateBitmap(16, 16, 1, 1, maskBits);
    ICONINFO info{TRUE, 0, 0, mask, bmp};
    const auto icon = mask ? CreateIconIndirect(&info) : nullptr;
    if (mask) DeleteObject(mask);
    DeleteObject(bmp);
    return icon;
}

class Tray {
public:
    Tray(Renderer& renderer, HANDLE stopping) : draw(renderer), stop(stopping) {
        size = GetPrivateProfileIntW(L"pixel", L"size", 1, ini.c_str());
        fps = GetPrivateProfileIntW(L"pixel", L"fps", 60, ini.c_str());
        if (!validSize(size)) size = 1;
        if (!validFps(fps)) fps = 60;
        wchar_t name[64]{};
        GetPrivateProfileStringW(L"pixel", L"display", L"", name, ARRAYSIZE(name), ini.c_str());
        device = name;
    }
    int run() {
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = controlClass;
        wc.lpfnWndProc = windowProc;
        if (!RegisterClassW(&wc)) return 2;
        hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, controlClass, title, WS_POPUP,
            0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
        if (!hwnd) return 2;
        restartMsg = RegisterWindowMessageW(L"TaskbarCreated");
        apply();
        if (!cleanUpdateCache()) SetTimer(hwnd, 2, 2000, nullptr);
        std::thread watcher([this] {
            watchHost(stop, [this](const HostView& view) {
                { std::lock_guard lock(hostMutex); pendingHost = view; }
                PostMessageW(hwnd, hostMsg, 0, 0);
            });
        });
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        SetEvent(stop);
        if (cancelProbe) SetEvent(cancelProbe.get());
        watcher.join();
        if (observer.joinable()) observer.join();
        Shell_NotifyIconW(NIM_DELETE, &icon);
        DestroyWindow(hwnd);
        if (onIcon) DestroyIcon(onIcon);
        if (offIcon) DestroyIcon(offIcon);
        return 0;
    }
private:
    Renderer& draw;
    HANDLE stop;
    HWND hwnd{};
    HICON onIcon{monitorIcon(true)}, offIcon{monitorIcon(false)};
    NOTIFYICONDATAW icon{sizeof icon};
    UINT restartMsg{};
    bool installed{}, active{}, hasDisplay{};
    Mode mode{Mode::Auto};
    int size{}, fps{}, effectiveSize{}, effectiveFps{};
    HostView host, pendingHost;
    std::mutex hostMutex;
    Traffic policy{Traffic::Idle};
    uint64_t restoredGroup{};
    UpdateUI updater;
    const std::wstring ini{iniPath()};
    std::wstring device, measured, saveNotice;
    std::vector<Display> screens;
    std::thread observer;
    winrt::handle cancelProbe;
    Measurement lastResult;
    bool measuring{};

    static LRESULT CALLBACK windowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto self = reinterpret_cast<Tray*>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (self && self->hwnd) return self->handle(msg, wp, lp);
        return DefWindowProcW(w, msg, wp, lp);
    }
    std::wstring status() const {
        if (draw.error) return L"绘制错误 " + std::to_wstring(draw.error.load());
        if (mode == Mode::Paused) return L"已暂停";
        if (!hasDisplay) return L"所选显示器已离线";
        if (policy == Traffic::PublicRelay) return L"默认公共中转 · 补帧上限 15 FPS";
        if (policy == Traffic::LimitedRelay) return L"中转 · 已自动降速";
        if (policy == Traffic::RestoredRelay) return L"中转 · 本次使用我的设置";
        if (policy == Traffic::LimitedUnknown) return L"视频路径未知 · 已限速";
        if (host.desktops < 0) return L"等候 AirHand 被控端状态";
        if (!host.desktops) return mode == Mode::Manual ? L"本机手动测试" : L"等候桌面会话";
        return L"桌面视频直连";
    }
    void notice(const wchar_t* text, DWORD kind = NIIF_INFO, const wchar_t* heading = title) {
        auto hint = icon;
        hint.uFlags = NIF_INFO;
        hint.dwInfoFlags = kind;
        wcsncpy_s(hint.szInfoTitle, heading, _TRUNCATE);
        wcsncpy_s(hint.szInfo, text, _TRUNCATE);
        Shell_NotifyIconW(NIM_MODIFY, &hint);
    }
    void updateIcon() {
        icon.hWnd = hwnd;
        icon.uID = 1;
        icon.uCallbackMessage = trayMsg;
        icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
        icon.hIcon = active && !draw.error ? onIcon : offIcon;
        if (!icon.hIcon) icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        auto tip = std::wstring(title) + L"\n" + status();
        if (active) tip += L" · " + std::to_wstring(effectiveSize) + L" px · " + std::to_wstring(effectiveFps) + L" FPS";
        wcsncpy_s(icon.szTip, tip.c_str(), _TRUNCATE);
        if (installed && Shell_NotifyIconW(NIM_MODIFY, &icon)) return;
        installed = Shell_NotifyIconW(NIM_ADD, &icon) != FALSE;
        if (installed) {
            icon.uVersion = NOTIFYICON_VERSION_4;
            Shell_NotifyIconW(NIM_SETVERSION, &icon);
            KillTimer(hwnd, 1);
        } else SetTimer(hwnd, 1, 3000, nullptr);
    }
    void apply(bool groupChanged = false) {
        if (measuring) SetEvent(cancelProbe.get());
        measured.clear();
        screens = displays();
        auto d = selectDisplay(screens, device);
        hasDisplay = d != nullptr;
        const auto previous = policy;
        policy = trafficPolicy(host, mode == Mode::Manual, mode == Mode::Paused, restoredGroup);
        const auto marker = hasDisplay ? effectiveMarker(policy, size, fps) : MarkerSettings{};
        active = marker.fps > 0;
        effectiveSize = marker.size;
        effectiveFps = marker.fps;
        DrawPlan plan{active, d ? d->bounds.left : 0, d ? d->bounds.top : 0, effectiveSize, effectiveFps};
        draw.configure(plan);
        updateIcon();
        if (previous != policy || groupChanged) {
            KillTimer(hwnd, 3);
            if (policy == Traffic::PublicRelay)
                notice(L"你正在使用 AirHand 作者提供的公共中转。为节省共享带宽，让大家都能流畅使用，补帧已降至 1×1、15 FPS。",
                       NIIF_WARNING, L"公共中转带宽共享 · 补帧已降速");
            else if (policy == Traffic::LimitedRelay)
                notice(L"中转会消耗两端和服务器的流量。已降至 1×1、15 FPS；需要时可在托盘勾选“本次中转使用我的设置”。");
            else if (policy == Traffic::RestoredRelay && previous != Traffic::LimitedRelay)
                notice(L"当前正在通过中转传输，并使用你为本次连接恢复的设置。可从托盘切回节省流量模式。");
            else if (policy == Traffic::LimitedUnknown)
                SetTimer(hwnd, 3, 4000, nullptr);
        }
    }
    void measure() {
        const auto d = selectDisplay(screens, device);
        if (measuring || !d || !active) return;
        cancelProbe.attach(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!cancelProbe) { measured = L"无法建立测量任务"; return; }
        measuring = true;
        measured.clear();
        observer = std::thread([this, target = *d] {
            lastResult = measurePixel(target, 6, cancelProbe.get(), draw.submitted);
            PostMessageW(hwnd, measuredMsg, 0, 0);
        });
    }
    void finishMeasure() {
        if (!measuring) return;
        observer.join();
        measuring = false;
        if (WaitForSingleObject(cancelProbe.get(), 0) == WAIT_OBJECT_0)
            measured = L"设置或会话变化，已取消测量";
        else if (FAILED(lastResult.hr))
            measured = L"DXGI 测量失败 " + hexCode(lastResult.hr);
        else measured = L"DXGI 像素 " + oneDecimal(lastResult.pixelHz) + L" Hz，提交 " +
                        oneDecimal(lastResult.submittedHz) + L" Hz";
    }
    void save(const wchar_t* key, const std::wstring& value) {
        saveNotice = WritePrivateProfileStringW(L"pixel", key, value.c_str(), ini.c_str())
            ? L"" : L"目录只读，当前设置仅本次生效";
    }
    static void item(HMENU menu, UINT id, const std::wstring& name, bool checked = false) {
        AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : MF_UNCHECKED), id, name.c_str());
    }
    void menu(POINT anchor) {
        auto root = CreatePopupMenu();
        if (!root) return;
        AppendMenuW(root, MF_GRAYED, 0, status().c_str());
        if (host.desktops > 0) {
            auto detail = L"最近媒体路径：直连 " + std::to_wstring(host.direct) + L" / 中转 " +
                std::to_wstring(host.relay) + L" / 未知 " + std::to_wstring(host.desktops-host.direct-host.relay);
            AppendMenuW(root, MF_GRAYED, 0, detail.c_str());
            AppendMenuW(root, MF_GRAYED, 0, host.server == Server::UpstreamDefault ? L"服务器：上游默认公共服务" :
                host.server == Server::Other ? L"服务器：其他地址（运营方未核实）" : L"服务器：未知");
            if (!host.observing) AppendMenuW(root, MF_GRAYED, 0, L"媒体换路事件暂不可用");
        }
        if (active) {
            auto rate = L"生效 " + std::to_wstring(effectiveSize) + L"×" + std::to_wstring(effectiveSize) +
                L"、" + std::to_wstring(effectiveFps) + L" FPS · 实际提交 " + oneDecimal(draw.tenthsHz / 10.0) + L" Hz";
            AppendMenuW(root, MF_GRAYED, 0, rate.c_str());
        }
        if (!measured.empty()) AppendMenuW(root, MF_GRAYED, 0, measured.c_str());
        if (!saveNotice.empty()) AppendMenuW(root, MF_GRAYED, 0, saveNotice.c_str());
        AppendMenuW(root, (active && !measuring) ? MF_STRING : MF_GRAYED, 5,
                    measuring ? L"DXGI 正在测量…" : L"测量此屏幕的像素变化（6 秒）");
        AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
        item(root, 1, L"随桌面会话自动启停", mode == Mode::Auto);
        item(root, 2, L"手动持续启用", mode == Mode::Manual);
        item(root, 3, L"暂停", mode == Mode::Paused);
        const auto offeredGroup = host.sessionGroup;
        if (policy == Traffic::LimitedRelay || policy == Traffic::RestoredRelay)
            item(root, 8, L"本次中转使用我的设置", policy == Traffic::RestoredRelay);
        AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
        auto pixels = CreatePopupMenu(), speeds = CreatePopupMenu(), monitors = CreatePopupMenu();
        for (int s : sizes) item(pixels, 100 + s, std::to_wstring(s) + L" × " + std::to_wstring(s), size == s);
        for (int f : rates) item(speeds, 200 + f, std::to_wstring(f) + L" FPS", fps == f);
        item(monitors, 400, L"跟随主显示器", device.empty());
        // Keep this snapshot stable while the popup's nested message loop is running.
        const auto offered = screens;
        for (size_t i = 0; i < offered.size(); ++i) {
            const auto& d = offered[i];
            auto label = d.name + L"  " + std::to_wstring(d.bounds.right - d.bounds.left) + L"×" +
                std::to_wstring(d.bounds.bottom - d.bounds.top) + L"  " + std::to_wstring(d.refresh) + L" Hz";
            if (d.primary) label += L"（主）";
            item(monitors, 401 + static_cast<UINT>(i), label, device == d.name);
        }
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(pixels), L"像素大小");
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(speeds), L"目标帧率");
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(monitors), L"显示器");
        AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
        if (installedHere()) item(root, 6, L"登录 Windows 时启动", loginStartup());
        AppendMenuW(root, updater.busy() ? MF_GRAYED : MF_STRING, 7,
            updater.busy() ? L"正在访问 GitHub…" : L"检查 GitHub 更新…");
        item(root, 4, L"退出 Frame Keeper");
        if (anchor.x == -1 && anchor.y == -1) GetCursorPos(&anchor);
        // Only an explicit click / keyboard activation of the tray icon opens this menu.
        SetForegroundWindow(hwnd);
        const UINT choice = TrackPopupMenuEx(root, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                               anchor.x, anchor.y, hwnd, nullptr);
        DestroyMenu(root);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        Shell_NotifyIconW(NIM_SETFOCUS, &icon);
        if (!choice) return;
        if (choice == 4) { PostQuitMessage(0); return; }
        if (choice == 5) { measure(); return; }
        if (choice == 6) {
            if (!setLoginStartup(!loginStartup())) notice(L"登录启动设置未生效，请检查 Windows 的启动应用设置。");
            return;
        }
        if (choice == 7) { updater.check(hwnd); return; }
        if (choice == 8) {
            // A new connection can arrive while the tray menu is open.
            const auto previousGroup = host.sessionGroup;
            { std::lock_guard lock(hostMutex); host = pendingHost; }
            if (offeredGroup && offeredGroup == host.sessionGroup && host.relay && host.server != Server::UpstreamDefault)
                restoredGroup = restoredGroup == offeredGroup ? 0 : offeredGroup;
            apply(previousGroup != host.sessionGroup);
            return;
        }
        if (choice <= 3) mode = static_cast<Mode>(choice - 1);
        else if (choice >= 100 && choice < 200) { size = choice - 100; save(L"size", std::to_wstring(size)); }
        else if (choice >= 200 && choice < 400) { fps = choice - 200; save(L"fps", std::to_wstring(fps)); }
        else if (choice == 400 || choice - 401 < offered.size()) {
            device = choice == 400 ? L"" : offered[choice - 401].name;
            save(L"display", device);
        }
        apply();
    }
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == hostMsg) {
            const auto previousGroup = host.sessionGroup;
            { std::lock_guard lock(hostMutex); host = pendingHost; }
            apply(previousGroup != host.sessionGroup);
        } else if (msg == locateMsg) {
            auto hint = icon;
            hint.uFlags = NIF_INFO;
            hint.dwInfoFlags = NIIF_INFO;
            wcscpy_s(hint.szInfoTitle, title);
            wcscpy_s(hint.szInfo, L"已在系统托盘运行。右击小显示器图标可切换模式、调整像素或退出。");
            Shell_NotifyIconW(NIM_MODIFY, &hint);
        } else if (msg == UpdateUI::message) updater.complete(hwnd);
        else if (msg == measuredMsg) finishMeasure();
        else if (msg == WM_DISPLAYCHANGE) apply();
        else if (msg == WM_TIMER && wp == 1) updateIcon();
        else if (msg == WM_TIMER && wp == 2) { if (cleanUpdateCache()) KillTimer(hwnd, 2); }
        else if (msg == WM_TIMER && wp == 3) {
            KillTimer(hwnd, 3);
            if (policy == Traffic::LimitedUnknown)
                notice(L"尚未观察到视频路径，可能经过中转。当前上限为 1×1、15 FPS；需要完全停止时请选择“暂停”。");
        }
        else if (msg == restartMsg && restartMsg) { installed = false; updateIcon(); }
        else if (msg == trayMsg) {
            const auto event = LOWORD(lp);
            if (event == WM_CONTEXTMENU || event == NIN_SELECT || event == NIN_KEYSELECT)
                menu({static_cast<short>(LOWORD(wp)), static_cast<short>(HIWORD(wp))});
        } else if (msg == statusMsg) {
            switch (wp) {
            case 0: return host.desktops;
            case 1: return static_cast<int>(mode);
            case 2: return active && IsWindowVisible(draw.window);
            case 3: return size;
            case 4: return fps;
            case 5: return draw.tenthsHz;
            case 6: return host.direct;
            case 7: return host.relay;
            case 8: return static_cast<int>(host.server);
            case 9: return host.observing;
            case 10: return effectiveSize;
            case 11: return effectiveFps;
            case 12: return static_cast<int>(policy);
            }
            return 0;
        } else if (msg == WM_CLOSE || (msg == WM_ENDSESSION && wp)) PostQuitMessage(0);
        else return DefWindowProcW(hwnd, msg, wp, lp);
        return 0;
    }
};

int getStatus(const wchar_t* path) {
    auto w = FindWindowW(controlClass, nullptr);
    if (!w) return 2;
    const char* fields[]{"desktop_sessions", "mode_auto0_manual1_paused2", "visible",
                         "size", "target_fps", "submitted_tenths_hz", "direct", "relay",
                         "server_unknown0_default1_other2", "route_observer", "effective_size",
                         "effective_fps", "policy_idle0_full1_unknown2_relay3_public4_restored5"};
    std::ostringstream data;
    for (size_t i = 0; i < ARRAYSIZE(fields); ++i) {
        DWORD_PTR v{};
        if (!SendMessageTimeoutW(w, statusMsg, i, 0, SMTO_ABORTIFHUNG, 1000, &v)) return 3;
        data << fields[i] << '=' << static_cast<INT_PTR>(v) << '\n';
    }
    std::ofstream out{std::filesystem::path(path)};
    out << data.str();
    return out.good() ? 0 : 4;
}

int number(const wchar_t* arg) {
    wchar_t* end{};
    const long n = wcstol(arg, &end, 10);
    return *arg && !*end && n >= 0 && n <= 1000 ? static_cast<int>(n) : -1;
}
int probe(int argc, wchar_t** argv, HANDLE stop, Renderer& draw) {
    if (argc != 6 && argc != 7) return 2;
    const int fps = number(argv[2]), size = number(argv[3]), seconds = number(argv[4]);
    if ((fps != 0 && !validFps(fps)) || !validSize(size) || seconds < 1 || seconds > 120) return 2;
    const auto list = displays();
    auto target = selectDisplay(list, argc == 7 ? argv[6] : L"");
    if (!target) return 2;
    std::ofstream out{std::filesystem::path(argv[5])};
    if (!out) return 4;
    const auto foreground = GetForegroundWindow();
    std::atomic<int> desktopSessions{-1};
    std::atomic<int> effectiveFps{};
    auto adapt = [&](const HostView& view) {
        desktopSessions = view.desktops;
        auto policy = trafficPolicy(view, true, fps == 0);
        const auto marker = effectiveMarker(policy, size, fps);
        effectiveFps = marker.fps;
        draw.configure({marker.fps > 0, target->bounds.left, target->bounds.top, marker.size, marker.fps});
    };
    adapt({});
    std::thread watcher([&] { watchHost(stop, adapt); });
    // Warm up the marker before opening a temporary duplication stream.
    if (fps) for (int i = 0; i < 100 && !draw.submitted && !draw.error; ++i) Sleep(10);
    const bool focusHeld = GetForegroundWindow() == foreground;
    auto overlay = draw.window.load();
    const bool visible = overlay && IsWindowVisible(overlay);
    const bool passThrough = overlay && WindowFromPoint({target->bounds.left, target->bounds.top}) != overlay;
    const auto m = measurePixel(*target, seconds, stop, draw.submitted);
    const int sessions = desktopSessions.load();
    SetEvent(stop);
    watcher.join();
    out << std::fixed << std::setprecision(2)
        << "target_fps=" << fps << "\nsize=" << size << "\ndisplay=" << winrt::to_string(target->name)
        << "\ndisplay_hz=" << target->refresh << "\nseconds=" << m.seconds
        << "\nsubmitted_hz=" << m.submittedHz << "\ndxgi_pixel_change_hz=" << m.pixelHz
        << "\ndxgi_desktop_sample_hz=" << m.desktopHz << "\nobserved_pixel_changes=" << m.changes
        << "\ndesktop_sessions=" << sessions << "\neffective_fps_at_end=" << effectiveFps.load() << "\noverlay_visible=" << visible
        << "\nforeground_same_at_start=" << focusHeld << "\nhit_test_passed=" << passThrough
        << "\noverlay_focus_events=" << draw.focusEvents.load()
        << "\nrender_error=" << draw.error.load() << "\ndxgi_status=" << winrt::to_string(hexCode(m.hr)) << '\n';
    return out.good() && SUCCEEDED(m.hr) && !draw.error && (!effectiveFps || visible) ? 0 : 3;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        int argc{};
        auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!argv) return 2;
        struct Args { wchar_t** p; ~Args() { LocalFree(p); } } args{argv};
        if (argc == 3 && !wcscmp(argv[1], L"--status")) return getStatus(argv[2]);
        if (argc == 2 && !wcscmp(argv[1], L"--prepare-upgrade")) return prepareUpgrade();
        if (argc == 2 && !wcscmp(argv[1], L"--quit")) return closeInstalledKeeper();
        if (argc == 3 && !wcscmp(argv[1], L"--startup")) {
            if (!installedHere()) return 2;
            if (!wcscmp(argv[2], L"status")) return loginStartup() ? 0 : 1;
            if (!wcscmp(argv[2], L"on")) return setLoginStartup(true) ? 0 : 3;
            if (!wcscmp(argv[2], L"off")) return setLoginStartup(false) ? 0 : 3;
            return 2;
        }
        const bool adopt = argc == 2 && !wcscmp(argv[1], L"--adopt");
        const bool background = argc == 2 && !wcscmp(argv[1], L"--background");
        const bool test = argc >= 2 && !wcscmp(argv[1], L"--probe");
        if (!test && !adopt && !background && argc != 1) return 2;
        if (adopt && (!installedHere() || adoptPortableKeeper() != 0)) return 6;
        winrt::handle single{CreateMutexW(nullptr, FALSE, L"Local\\AirHandFrameKeeper.Instance")};
        if (!single) return 2;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            if (argc == 1) {
                if (auto tray = FindWindowW(controlClass, title)) PostMessageW(tray, locateMsg, 0, 0);
            }
            return test ? 5 : 0;
        }
        winrt::handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
        if (!stop) return 2;
        Renderer renderer{stop.get()};
        if (test) return probe(argc, argv, stop.get(), renderer);
        Tray tray{renderer, stop.get()};
        return tray.run();
    } catch (...) {
        return 1;
    }
}
