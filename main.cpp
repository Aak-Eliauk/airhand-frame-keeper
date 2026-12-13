#include "keeper.h"
#include "lifecycle.h"
#include "panel.h"
#include "panel_tools.h"
#include "update_ui.h"
#include <shellapi.h>
#include <wtsapi32.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace {
constexpr wchar_t controlClass[] = L"AirHandFrameKeeper.Tray";
constexpr wchar_t title[] = L"AirHand Frame Keeper";
const std::wstring versionedTitle = std::wstring(title) + L" v" + updates::version;
constexpr UINT trayMsg = WM_APP + 1, hostMsg = WM_APP + 2, measuredMsg = WM_APP + 3;
constexpr UINT statusMsg = WM_APP + 4;
constexpr UINT locateMsg = WM_APP + 5;
constexpr UINT_PTR quitAfterNotice = 74;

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
    Tray(Renderer& renderer, HANDLE stopping) : draw(renderer), stop(stopping),
        panel([this] { return panelView(); }, [this](const PanelChoice& choice) { panelChoice(choice); }, renderer.tenthsHz) {
        size = GetPrivateProfileIntW(L"pixel", L"size", 1, ini.c_str());
        fps = GetPrivateProfileIntW(L"pixel", L"fps", defaultFps, ini.c_str());
        if (!validSize(size)) size = 1;
        if (!validFps(fps)) fps = defaultFps;
        wchar_t name[64]{};
        GetPrivateProfileStringW(L"pixel", L"display", L"", name, ARRAYSIZE(name), ini.c_str());
        device = name;
    }
    int run(bool openWindow = false) {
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
        if (openWindow) showPanel();
        if (!cleanUpdateCache()) SetTimer(hwnd, 2, 2000, nullptr);
        std::thread watcher([this] {
            watchHost(stop, [this](const HostView& view) {
                {
                    std::lock_guard lock(hostMutex);
                    if (pendingHost.desktops > 0 && view.desktops <= 0) ++observationBreaks;
                    pendingHost = view;
                }
                PostMessageW(hwnd, hostMsg, 0, 0);
            });
        });
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (panel.window() && IsDialogMessageW(panel.window(), &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        privacy.stop();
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
    bool installed{}, active{}, hasDisplay{}, exiting{};
    Mode mode{Mode::Auto}, beforePause{Mode::Auto};
    int size{}, fps{}, effectiveSize{}, effectiveFps{};
    HostView host, pendingHost;
    std::mutex hostMutex;
    uint64_t observationBreaks{};
    Traffic policy{Traffic::Idle};
    uint64_t lowTrafficGroup{}, pausedPeriod{};
    UpdateUI updater;
    const std::wstring ini{iniPath()};
    PrivacyScreen privacy{ini, [this](const wchar_t* reason) { privacyEnded(reason); }};
    std::wstring device, measured, saveNotice, privacyNotice;
    std::vector<Display> screens;
    std::thread observer;
    winrt::handle cancelProbe;
    Measurement lastResult;
    bool measuring{};
    DesktopPopups badge, exitNotice;
    Panel panel;

    std::pair<HostView, uint64_t> latestHost() {
        std::lock_guard lock(hostMutex);
        return {pendingHost, observationBreaks};
    }
    void syncPrivacySession() {
        if (privacy.state() == PrivacyState::Off) return;
        auto [current, breaks] = latestHost();
        privacy.sessionChanged(current, breaks);
    }
    void privacyEnded(const wchar_t* reason) {
        privacyNotice.clear();
        const bool shown = exitNotice.privacyClosed(hwnd, displays(), reason);
        updateIcon();
        panel.refresh();
        if (!shown) notice(reason, NIIF_INFO, L"隐私屏保已关闭");
    }
    void closePrivacy(const wchar_t* reason) {
        if (privacy.state() != PrivacyState::Off) privacy.stop(reason);
    }
    void requestQuit() {
        if (exiting) return;
        if (privacy.state() == PrivacyState::Off) { PostQuitMessage(0); return; }
        exiting = true;
        if (panel.window()) ShowWindow(panel.window(), SW_HIDE);
        closePrivacy(L"Frame Keeper 正在退出");
        if (!SetTimer(hwnd, quitAfterNotice, DesktopPopups::privacyNoticeMs, nullptr)) PostQuitMessage(0);
    }
    void startPrivacy(PrivacyState requested, uint64_t offeredPeriod = 0) {
        auto [current, breaks] = latestHost();
        bool started = false;
        if (requested == PrivacyState::Session && (!offeredPeriod || current.desktopPeriod != offeredPeriod)) {
            privacyNotice = L"桌面连接已变化，请确认连接后再开启屏保";
        } else {
            started = privacy.start(hwnd, requested, displays(), current, breaks, privacyNotice);
            if (started) exitNotice.clear();
            syncPrivacySession();
        }
        updateIcon();
        panel.refresh();
        if (!started || (privacy.state() != PrivacyState::Off && privacy.hideCursor() && !privacy.cursorHidden()))
            notice(privacyNotice.c_str(), NIIF_WARNING);
    }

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
        if (pausedPeriod) return L"本次连接已暂停 · 结束后恢复原模式";
        if (draw.error) return L"绘制错误 " + std::to_wstring(draw.error.load());
        if (mode == Mode::Paused) return L"已暂停";
        if (!hasDisplay) return L"所选显示器已离线";
        if (policy == Traffic::PublicRelay) return L"默认公共中转 · 补帧上限 15 FPS";
        if (policy == Traffic::LimitedRelay) return L"中转 · 已手动开启省流量";
        if (policy == Traffic::OtherRelay) return L"中转 · 使用所选帧率";
        if (policy == Traffic::UnknownPath) return L"媒体路径未知 · 使用所选帧率";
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
        auto tip = versionedTitle + L"\n" + status();
        if (privacy.state() != PrivacyState::Off) tip += L" · 隐私屏保已开启";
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
        syncPrivacySession();
        if (host.desktops >= 0 && host.desktopPeriod != pausedPeriod) pausedPeriod = 0;
        if (measuring) SetEvent(cancelProbe.get());
        measured.clear();
        screens = displays();
        auto d = selectDisplay(screens, device);
        hasDisplay = d != nullptr;
        const auto previous = policy;
        policy = trafficPolicy(host, mode == Mode::Manual, mode == Mode::Paused || pausedPeriod != 0, lowTrafficGroup);
        const auto marker = hasDisplay ? effectiveMarker(policy, size, fps) : MarkerSettings{};
        active = marker.fps > 0;
        effectiveSize = marker.size;
        effectiveFps = marker.fps;
        DrawPlan plan{active, d ? d->bounds.left : 0, d ? d->bounds.top : 0, effectiveSize, effectiveFps};
        draw.configure(plan);
        updateIcon();
        panel.refresh();
        if (previous != policy || groupChanged) {
            if (policy == Traffic::PublicRelay)
                notice(L"媒体正在经过官方中转 39.105.40.56:4433。为节省共享带宽，让大家都能流畅使用，补帧上限为 1×1、15 FPS。",
                       NIIF_WARNING, L"公共中转带宽共享 · 补帧上限 15 FPS");
            else if (policy == Traffic::OtherRelay && previous != Traffic::LimitedRelay)
                notice(L"当前使用中转，两端和服务器都会消耗流量。可在主窗口的“概览”中开启本次连接的省流量模式。");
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
    PanelView panelView() const {
        PanelView v;
        v.mode = mode;
        v.sessionPaused = pausedPeriod != 0;
        v.size = size;
        v.fps = fps;
        v.effectiveSize = effectiveSize;
        v.effectiveFps = effectiveFps;
        v.active = active && !draw.error;
        v.hasDisplay = hasDisplay;
        v.renderError = draw.error != 0;
        v.measuring = measuring;
        v.updating = updater.busy();
        v.installed = installedHere();
        v.startup = v.installed && loginStartup();
        v.host = host;
        v.policy = policy;
        v.status = status();
        v.device = device;
        v.measured = measured;
        v.notice = saveNotice;
        v.privacyNotice = privacyNotice;
        v.privacyState = privacy.state();
        v.guardLocalInput = privacy.guardLocalInput();
        v.hideCursor = privacy.hideCursor();
        v.customImage = privacy.customImage();
        v.privacyName = privacy.imageName();
        v.thumbnail = privacy.thumbnail();
        v.screens = screens;
        return v;
    }
    void showPanel() {
        privacy.prepareThumbnail();
        if (!panel.open()) notice(L"无法打开主窗口。请重新运行 Frame Keeper。", NIIF_WARNING);
    }
    void setMode(Mode next) {
        pausedPeriod = 0;
        if (next == Mode::Paused && mode != Mode::Paused) beforePause = mode;
        mode = next;
        apply();
    }
    void togglePause() {
        if (pausedPeriod) setMode(mode);
        else setMode(mode == Mode::Paused ? beforePause : Mode::Paused);
    }
    void panelChoice(const PanelChoice& c) {
        if (exiting) return;
        switch (c.control) {
        case IDC_MODE: setMode(static_cast<Mode>(c.value)); return;
        case IDC_PAUSE: togglePause(); return;
        case IDC_PRIVACY_ACTION:
            if (c.value && privacy.state() == PrivacyState::Off) startPrivacy(PrivacyState::Session, c.group);
            else if (!c.value) closePrivacy(L"通过主窗口手动关闭");
            return;
        case IDC_PIXEL_SIZE: size = c.value; save(L"size", std::to_wstring(size)); break;
        case IDC_FPS: fps = c.value; save(L"fps", std::to_wstring(fps)); break;
        case IDC_DISPLAY: device = c.device; save(L"display", device); break;
        case IDC_MEASURE: measure(); panel.refresh(); return;
        case IDC_UPDATE: updater.check(hwnd); panel.refresh(); return;
        case IDC_PRIVACY_INPUT:
            privacy.setGuardLocalInput(c.value != 0, privacyNotice);
            panel.refresh();
            return;
        case IDC_PRIVACY_CURSOR:
            privacy.setHideCursor(c.value != 0, privacyNotice);
            panel.refresh();
            return;
        case IDC_PRIVACY_PICK:
            privacy.pick(panel.window(), privacyNotice);
            panel.refresh();
            return;
        case IDC_PRIVACY_RESET:
            privacy.selectImage(L"", privacyNotice);
            panel.refresh();
            return;
        case IDC_PRIVACY_PREVIEW:
            if (privacy.state() == PrivacyState::Off) startPrivacy(PrivacyState::Preview);
            else closePrivacy(L"通过设置页手动关闭");
            return;
        case IDC_IDENTIFY: {
            const auto current = displays();
            const auto d = selectDisplay(current, device);
            saveNotice = !d ? L"所选显示器已离线" :
                badge.identify(panel.window(), *d, static_cast<size_t>(d - current.data()) + 1)
                    ? L"已在所选显示器上显示编号，2 秒后关闭" : L"无法显示编号，请重试";
            panel.refresh();
            return;
        }
        case IDC_DIAGNOSTICS:
            saveNotice = copyDiagnosticText(panel.window(), diagnosticSummary(panelView(), draw.tenthsHz.load()))
                ? L"已将脱敏诊断信息复制到剪贴板" : L"无法写入剪贴板，请稍后重试";
            panel.refresh();
            return;
        case IDC_STARTUP:
            saveNotice = setLoginStartup(c.value != 0) ? L"" : L"登录启动设置未生效，请检查 Windows 的启动应用设置。";
            panel.refresh();
            return;
        case IDC_SAVER: {
            const auto previousGroup = host.sessionGroup;
            { std::lock_guard lock(hostMutex); host = pendingHost; }
            if (c.group && c.group == host.sessionGroup && host.relay && host.server != Server::UpstreamDefault)
                lowTrafficGroup = c.value ? c.group : 0;
            apply(previousGroup != host.sessionGroup);
            return;
        }
        default: return;
        }
        apply();
    }
    void menu(POINT anchor) {
        auto root = CreatePopupMenu();
        if (!root) return;
        auto modes = CreatePopupMenu(), monitors = CreatePopupMenu(), speeds = CreatePopupMenu();
        if (!modes || !monitors || !speeds) {
            for (auto m : {modes, monitors, speeds, root}) if (m) DestroyMenu(m);
            return;
        }
        constexpr UINT modeBase = 10, fpsBase = 20, displayBase = 100;
        for (UINT i = 0; i < std::size(modeNames); ++i)
            menuChoice(modes, modeBase + i, modeNames[i], i == static_cast<UINT>(mode));
        for (UINT i = 0; i < std::size(markerRates); ++i)
            menuChoice(speeds, fpsBase + i, std::to_wstring(markerRates[i]) + L" FPS", markerRates[i] == fps);
        // A display can be disconnected while the shell's popup loop is active.
        const auto offered = displayChoices(screens, device);
        const auto offeredPeriod = host.desktopPeriod, offeredPause = pausedPeriod;
        const bool offeredPrivacy = privacy.state() != PrivacyState::Off;
        for (size_t i = 0; i < offered.size(); ++i)
            menuChoice(monitors, displayBase + static_cast<UINT>(i), offered[i].label, offered[i].name == device);
        AppendMenuW(root, MF_STRING, 1, L"打开主窗口");
        AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(modes), L"运行模式");
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(monitors), L"显示器");
        AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(speeds), L"目标帧率");
        AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
        const bool canCover = offeredPrivacy || (host.desktops > 0 && offeredPeriod);
        AppendMenuW(root, MF_STRING | (canCover ? MF_ENABLED : MF_GRAYED) | (offeredPrivacy ? MF_CHECKED : 0), 5,
                    offeredPrivacy ? L"关闭隐私屏保" : L"开启隐私屏保");
        const bool canPauseSession = mode != Mode::Paused && (offeredPause || (host.desktops > 0 && offeredPeriod));
        AppendMenuW(root, MF_STRING | (canPauseSession ? MF_ENABLED : MF_GRAYED), 4,
                    offeredPause ? L"恢复本次连接补帧" : L"仅暂停本次连接");
        AppendMenuW(root, MF_STRING, 2, mode == Mode::Paused ? L"恢复补帧" : L"暂停补帧");
        AppendMenuW(root, MF_STRING, 3, L"退出 Frame Keeper");
        SetMenuDefaultItem(root, 1, FALSE);
        if (anchor.x == -1 && anchor.y == -1) GetCursorPos(&anchor);
        SetForegroundWindow(hwnd);
        const auto choice = TrackPopupMenuEx(root, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                              anchor.x, anchor.y, hwnd, nullptr);
        DestroyMenu(root);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        if (choice == 1) { showPanel(); return; }
        Shell_NotifyIconW(NIM_SETFOCUS, &icon);
        if (choice == 2) setMode(mode == Mode::Paused ? beforePause : Mode::Paused);
        else if (choice == 5 && canCover) {
            if (offeredPrivacy) closePrivacy(L"通过托盘手动关闭");
            else if (privacy.state() == PrivacyState::Off) startPrivacy(PrivacyState::Session, offeredPeriod);
        }
        else if (choice == 4 && canPauseSession) {
            const auto previousGroup = host.sessionGroup;
            { std::lock_guard lock(hostMutex); host = pendingHost; }
            if (offeredPause && pausedPeriod == offeredPause) pausedPeriod = 0;
            else if (!offeredPause && offeredPeriod && host.desktopPeriod == offeredPeriod &&
                     host.desktops > 0 && mode != Mode::Paused) pausedPeriod = offeredPeriod;
            apply(previousGroup != host.sessionGroup);
        }
        else if (choice == 3) requestQuit();
        else if (choice >= modeBase && choice < modeBase + std::size(modeNames))
            panelChoice({IDC_MODE, static_cast<int>(choice - modeBase)});
        else if (choice >= fpsBase && choice < fpsBase + std::size(markerRates))
            panelChoice({IDC_FPS, markerRates[choice - fpsBase]});
        else if (choice >= displayBase && choice - displayBase < offered.size())
            panelChoice({IDC_DISPLAY, 0, offered[choice - displayBase].name});
    }
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
        if (exiting && (msg == trayMsg || msg == locateMsg)) return 0;
        if (msg == hostMsg) {
            const auto previousGroup = host.sessionGroup;
            { std::lock_guard lock(hostMutex); host = pendingHost; }
            apply(previousGroup != host.sessionGroup);
        } else if (msg == locateMsg) {
            showPanel();
        } else if (msg == UpdateUI::message) {
            updater.complete(hwnd, panel.window() ? panel.window() : hwnd);
            panel.refresh();
        } else if (msg == measuredMsg) { finishMeasure(); panel.refresh(); }
        else if (msg == WM_DISPLAYCHANGE) {
            apply();
            privacy.displaysChanged(screens, privacyNotice);
        }
        else if (msg == PrivacyGuard::shortcutMessage) privacy.localShortcut(static_cast<UINT>(wp), static_cast<DWORD>(lp));
        else if (msg == WM_HOTKEY && wp == PrivacyScreen::escapeId)
            closePrivacy(lp ? L"使用了快捷键 Ctrl+Alt+F11" : L"收到手动关闭请求");
        else if (msg == PrivacyScreen::presentationMsg ||
                 (msg == WM_TIMER && (wp == PrivacyScreen::presentationTimer || wp == PrivacyScreen::settleTimer))) {
            privacy.checkPresentation(privacyNotice);
        }
        else if (msg == WM_TIMER && wp == PrivacyScreen::previewTimer) {
            privacy.expirePreview();
        }
        else if (msg == WM_WTSSESSION_CHANGE && (wp == WTS_SESSION_LOCK || wp == WTS_SESSION_LOGOFF ||
                 wp == WTS_REMOTE_DISCONNECT || wp == WTS_CONSOLE_DISCONNECT)) closePrivacy(L"Windows 会话已锁定或切换");
        else if (msg == WM_POWERBROADCAST && wp == PBT_APMSUSPEND) {
            closePrivacy(L"电脑即将进入睡眠");
            return TRUE;
        }
        else if (msg == WM_TIMER && wp == quitAfterNotice && exiting) PostQuitMessage(0);
        else if (msg == WM_TIMER && wp == 1) updateIcon();
        else if (msg == WM_TIMER && wp == 2) { if (cleanUpdateCache()) KillTimer(hwnd, 2); }
        else if (msg == restartMsg && restartMsg) { installed = false; updateIcon(); }
        else if (msg == trayMsg) {
            const auto event = LOWORD(lp);
            if (event == WM_CONTEXTMENU)
                menu({static_cast<short>(LOWORD(wp)), static_cast<short>(HIWORD(wp))});
            else if (event == NIN_SELECT || event == NIN_KEYSELECT) showPanel();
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
            case 13: return pausedPeriod != 0;
            case 14: return static_cast<int>(privacy.state());
            case 15: return privacy.guardLocalInput();
            case 16: return privacy.hideCursor();
            case 17: return privacy.cursorHidden();
            }
            return 0;
        } else if (msg == WM_CLOSE) requestQuit();
        else if (msg == WM_ENDSESSION && wp) PostQuitMessage(0);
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
                         "effective_fps", "policy_idle0_full1_unknown2_manual_low3_public4_other5", "paused_this_connection",
                         "privacy_off0_preview1_session2", "privacy_guard_enabled", "privacy_hide_cursor", "privacy_cursor_hidden"};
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
        if (argc > 1 && !wcscmp(argv[1], L"--privacy-guard")) return runPrivacyGuard(argc, argv);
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
        const bool adoptShow = argc == 2 && !wcscmp(argv[1], L"--adopt-show");
        const bool adopt = adoptShow || (argc == 2 && !wcscmp(argv[1], L"--adopt"));
        const bool background = argc == 2 && !wcscmp(argv[1], L"--background");
        const bool test = argc >= 2 && !wcscmp(argv[1], L"--probe");
        if (!test && !adopt && !background && argc != 1) return 2;
        if (adopt && (!installedHere() || adoptPortableKeeper() != 0)) return 6;
        winrt::handle single{CreateMutexW(nullptr, FALSE, L"Local\\AirHandFrameKeeper.Instance")};
        if (!single) return 2;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            if (argc == 1 || adoptShow) {
                // A desktop shortcut can race the resident's sign-in startup.
                for (int attempt = 0; attempt < 40; ++attempt) {
                    if (auto tray = FindWindowW(controlClass, title)) {
                        DWORD pid{};
                        GetWindowThreadProcessId(tray, &pid);
                        if (pid) AllowSetForegroundWindow(pid);
                        if (PostMessageW(tray, locateMsg, 0, 0)) return 0;
                    }
                    Sleep(50);
                }
                return 2;
            }
            return test ? 5 : 0;
        }
        winrt::handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
        if (!stop) return 2;
        Renderer renderer{stop.get()};
        if (test) return probe(argc, argv, stop.get(), renderer);
        Tray tray{renderer, stop.get()};
        return tray.run(argc == 1 || adoptShow);
    } catch (...) {
        return 1;
    }
}
