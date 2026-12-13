#include "../panel.h"
#include "../panel_tools.h"
#include <iostream>
#include <stdexcept>

namespace {
struct Paints {
    HWND rate{};
    bool settingRate{};
    unsigned immediateRateDraws{}, ratePaints{}, otherPaints{}, hiddenWrites{};
};

LRESULT CALLBACK observe(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    auto& counts = *reinterpret_cast<Paints*>(data);
    if (msg == WM_SETTEXT && !IsWindowVisible(w)) ++counts.hiddenWrites;
    if (msg == WM_SETTEXT && w == counts.rate) {
        counts.settingRate = true;
        auto result = DefSubclassProc(w, msg, wp, lp);
        counts.settingRate = false;
        return result;
    }
    if (msg == WM_CTLCOLORSTATIC && counts.settingRate && reinterpret_cast<HWND>(lp) == counts.rate) {
        ++counts.immediateRateDraws;
    }
    if (msg == WM_PAINT) {
        if (w == counts.rate) ++counts.ratePaints;
        else if (GetWindowLongPtrW(w, GWL_STYLE) & WS_CHILD) ++counts.otherPaints;
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(w, observe, id);
    return DefSubclassProc(w, msg, wp, lp);
}

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void flush(HWND dialog) {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (!IsDialogMessageW(dialog, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

void testPrivacyInput() {
    std::array<bool, 256> held{};
    held[VK_LBUTTON] = held[VK_LSHIFT] = true;
    LocalInputFilter filter(held);
    for (bool up : {false, true}) {
        require(filter.key('A', false, up) == InputAction::Ignore, "physical keyboard passed through");
        require(filter.key('A', true, up) == InputAction::Pass, "injected typing blocked");
    }
    require(filter.key(VK_ESCAPE, true, false) == InputAction::Pass &&
            filter.key(VK_ESCAPE, false, false) == InputAction::Ignore &&
            filter.key(VK_ESCAPE, false, true) == InputAction::Ignore, "plain Escape exited the screen");
    require(filter.key(VK_LSHIFT, false, true) == InputAction::Pass &&
            filter.key(VK_LSHIFT, false, true) == InputAction::Ignore, "release of a previously held key");
    filter.key(VK_RCONTROL, false, false);
    filter.key(VK_LMENU, false, false);
    require(filter.key(VK_F11, false, false) == InputAction::Exit, "physical escape shortcut");
    filter.key(VK_RCONTROL, false, true);
    require(filter.key(VK_F11, false, false) == InputAction::Ignore, "released modifier still counted");
    for (auto msg : {WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_RBUTTONUP, WM_MOUSEWHEEL, WM_MOUSEHWHEEL, WM_XBUTTONDOWN}) {
        require(filter.mouse(msg, 0, false) == InputAction::Ignore && filter.mouse(msg, 0, true) == InputAction::Pass,
                "physical and injected mouse input");
    }
    require(filter.mouse(WM_LBUTTONUP, 0, false) == InputAction::Pass &&
            filter.mouse(WM_LBUTTONUP, 0, false) == InputAction::Ignore, "release of a previously held button");
}

void testCtrlEscape() {
    for (bool block : {false, true}) {
        const auto other = block ? InputAction::Ignore : InputAction::Pass;
        for (auto ctrl : {VK_LCONTROL, VK_RCONTROL}) {
            LocalInputFilter keys({}, block);
            require(keys.key(ctrl, true, false) == InputAction::Pass && keys.key(VK_ESCAPE, false, false) == other &&
                    keys.key(VK_ESCAPE, false, true) == other, "remote Ctrl armed a physical Escape");
            keys.key(ctrl, false, false);
            require(keys.key(VK_ESCAPE, true, false) == InputAction::Pass && keys.key(VK_ESCAPE, true, true) == InputAction::Pass,
                    "remote Escape was intercepted");
            require(keys.key(VK_ESCAPE, false, false) == InputAction::Ignore &&
                    keys.key(VK_ESCAPE, false, false) == InputAction::Ignore &&
                    keys.key(VK_ESCAPE, false, true) == InputAction::Exit, "Ctrl+Esc did not consume the chord and exit once");
            keys.key(ctrl, false, true);
            require(keys.key(VK_ESCAPE, false, true) == other, "duplicate key-up exited again");
        }
        for (auto extra : {VK_LSHIFT, VK_RMENU, VK_LWIN}) {
            LocalInputFilter keys({}, block);
            keys.key(VK_LCONTROL, false, false);
            keys.key(extra, false, false);
            require(keys.key(VK_ESCAPE, false, false) == other && keys.key(VK_ESCAPE, false, true) == other,
                    "another Windows shortcut exited the screen");
        }
        std::array<bool, 256> held{};
        held[VK_LCONTROL] = true;
        LocalInputFilter keys(held, block);
        require(keys.key(VK_ESCAPE, false, false) == other, "preexisting Ctrl armed the shortcut");
        keys.key(VK_RCONTROL, false, false);
        require(keys.key(VK_ESCAPE, false, false) == other && keys.key(VK_ESCAPE, false, true) == other,
                "holding Esc before Ctrl armed a repeat");
        held[VK_LSHIFT] = held[VK_ESCAPE] = true;
        LocalInputFilter afterRemote(held, block);
        afterRemote.key(VK_SHIFT, true, true);
        afterRemote.key(VK_ESCAPE, true, true);
        afterRemote.key(VK_RCONTROL, false, false);
        require(afterRemote.key(VK_ESCAPE, false, false) == InputAction::Ignore &&
                afterRemote.key(VK_ESCAPE, false, true) == InputAction::Exit, "controller release left the chord unavailable");
    }
}

void testExitNotices() {
    auto owner = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", nullptr, WS_POPUP, 0, 0, 1, 1,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    require(owner != nullptr, "test notice owner");
    const std::vector<Display> screens{{nullptr, {0, 0, 800, 600}, L"A", 60, true},
        {nullptr, {-800, 0, 0, 600}, L"B", 60, false}, {nullptr, {0, 0, 800, 600}, L"C", 60, false}};
    const wchar_t* windowClass = L"AirHandFrameKeeper.PrivacyExitNotice";
    auto present = [&] {
        std::vector<HWND> result;
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, windowClass, nullptr));) result.push_back(w);
        return result;
    };
    DesktopPopups popups;
    auto foreground = GetForegroundWindow();
    require(popups.privacyClosed(owner, screens, L"5 秒试显已结束"), "cannot show privacy exit notice");
    auto found = present();
    require(found.size() == 2 && GetForegroundWindow() == foreground, "notice count or activation");
    unsigned locations = 0;
    for (auto w : found) {
        DWORD affinity = ~0u; RECT bounds{}; wchar_t text[96]{};
        GetWindowTextW(w, text, ARRAYSIZE(text));
        require(IsWindowVisible(w) && GetWindow(w, GW_OWNER) == owner && GetWindowDisplayAffinity(w, &affinity) &&
                affinity == WDA_NONE && std::wstring(text) == L"隐私屏保已关闭 · 5 秒试显已结束",
                "exit notice missing from capture or wrong content");
        require(SendMessageW(w, WM_NCHITTEST, 0, 0) == HTTRANSPARENT &&
                SendMessageW(w, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE, "notice intercepted input");
        require(GetWindowRect(w, &bounds) && bounds.top >= 0 && bounds.bottom <= 600, "notice outside screen");
        locations |= bounds.left >= 0 && bounds.right <= 800 ? 1u : bounds.left >= -800 && bounds.right <= 0 ? 2u : 0;
    }
    require(locations == 3, "correct screen positions");
    popups.clear();
    require(present().empty(), "stale notice after clear");
    DestroyWindow(owner);
}

void testBlackDefault() {
    const RECT rect{0, 0, 160, 90};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), rect.right, -rect.bottom, 1, 32, BI_RGB};
    auto dc = CreateCompatibleDC(nullptr);
    DWORD* pixels{};
    auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    require(dc && bitmap, "black image test surface");
    auto old = SelectObject(dc, bitmap);
    for (bool thumbnail : {false, true}) {
        FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        drawPrivacyImage(dc, rect, nullptr, thumbnail);
        GdiFlush();
        require(std::all_of(pixels, pixels + rect.right * rect.bottom, [](DWORD p){ return !(p & 0xffffff); }),
                "default privacy screen contains nonblack pixels");
    }
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

void testPrivacyLifetime() {
    auto owner = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Frame Keeper test", WS_POPUP,
                                 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    require(owner != nullptr, "cannot create privacy test owner");
    wchar_t temp[MAX_PATH]{};
    struct TempIni { wchar_t path[MAX_PATH]{}; ~TempIni() { if (*path) DeleteFileW(path); } } ini;
    require(GetTempPathW(MAX_PATH, temp) && GetTempFileNameW(temp, L"afk", 0, ini.path), "test settings file");
    std::vector<std::wstring> exits;
    PrivacyScreen privacy(ini.path, [&](const wchar_t* message) { exits.emplace_back(message); });
    std::wstring notice;
    const std::vector<Display> outputs{{nullptr, {12, 12, 44, 44}, L"test", 60, true}};
    HostView connected{1, 1, 0, Server::Other, true, 1, 11};
    auto cover = [] { return FindWindowW(L"AirHandFrameKeeper.PrivacyScreen", nullptr); };
    require(!privacy.start(owner, PrivacyState::Session, outputs, {}, 0, notice), "shield enabled without a session");
    require(privacy.start(owner, PrivacyState::Preview, outputs, {}, 0, notice), "cannot preview on private desktop");
    require(cover() && !privacy.expirePreview(), "preview missing or expired early");
    auto originalCover = cover();
    require(!privacy.hideCursor() && !privacy.cursorHidden() && privacy.guardLocalInput(), "legacy cursor default");
    privacy.setHideCursor(true, notice);
    require(privacy.cursorHidden() && PrivacyScreen(ini.path).hideCursor(), "live cursor hiding or persistence failed");
    privacy.setHideCursor(false, notice);
    require(!privacy.cursorHidden() && !PrivacyScreen(ini.path).hideCursor() && privacy.guardLocalInput() &&
            cover() == originalCover && exits.empty(), "restoring cursor disturbed the preview");
    auto module = GetModuleHandleW(nullptr);
    INITCOMMONCONTROLSEX cc{sizeof cc, ICC_WIN95_CLASSES};
    require(InitCommonControlsEx(&cc) != FALSE, "tooltip controls");
    auto popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW, nullptr,
                                 WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, owner, nullptr, module, nullptr);
    wchar_t tipText[] = L"Example tooltip";
    TOOLINFOW tip{sizeof tip}; tip.uFlags = TTF_TRACK | TTF_ABSOLUTE; tip.hwnd = owner; tip.uId = 1; tip.lpszText = tipText;
    require(popup && SendMessageW(popup, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tip)), "native tooltip");
    SendMessageW(popup, TTM_TRACKPOSITION, 0, MAKELPARAM(15, 15));
    SendMessageW(popup, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&tip));
    require(IsWindowVisible(popup) && SetWindowPos(popup, HWND_TOPMOST, 15, 15, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE),
            "native hover popup did not open");
    auto appearsAbove = [](HWND first, HWND second) {
        for (auto w = GetWindow(second, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) if (w == first) return true;
        return false;
    };
    require(appearsAbove(popup, cover()), "hover popup never appeared above shield");
    auto focus = GetForegroundWindow();
    require(privacy.checkPresentation(notice) && appearsAbove(cover(), popup) && GetForegroundWindow() == focus,
            "hover popup remains above shield or focus changed");
    DestroyWindow(popup);
    privacy.sessionChanged(connected, 0);
    privacy.sessionChanged({0}, 1);
    require(!cover() && privacy.state() == PrivacyState::Off && exits.size() == 1 &&
            exits.front() == L"最后一个桌面控制端已断开", "disconnect exit notification");
    privacy.stop(L"重复关闭");
    require(exits.size() == 1, "duplicate exit notification");

    privacy.setHideCursor(true, notice);
    privacy.setGuardLocalInput(false, notice);
    require(!privacy.cursorHidden() && privacy.start(owner, PrivacyState::Session, outputs, connected, 1, notice) &&
            privacy.cursorHidden() && !privacy.guardLocalInput(), "saved cursor choice with local input allowed");
    auto otherController = connected;
    ++otherController.desktops;
    privacy.sessionChanged(otherController, 1);
    privacy.sessionChanged(connected, 1);
    require(cover() && privacy.state() == PrivacyState::Session, "a remaining controller lost its shield");
    privacy.sessionChanged(connected, 2);
    require(!cover() && privacy.state() == PrivacyState::Off && !privacy.cursorHidden() && privacy.hideCursor(),
            "disconnect failed to clear the screen and release the cursor");
    require(privacy.start(owner, PrivacyState::Session, outputs, connected, 2, notice), "cannot restart shield");
    ++connected.desktopPeriod;
    privacy.sessionChanged(connected, 2);
    require(!cover() && privacy.state() == PrivacyState::Off, "replacement session inherited a shield");
    require(RegisterHotKey(owner, 101, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F11) != FALSE, "reserve alternate shortcut");
    require(privacy.start(owner, PrivacyState::Preview, outputs, {}, 3, notice), "busy alternate shortcut disabled Ctrl+Esc");
    privacy.stop();
    require(UnregisterHotKey(owner, 101) != FALSE, "another application's reserved shortcut was unregistered");
    DestroyWindow(owner);
}

void testPanel() {
    std::atomic<int> rate{150};
    PanelView view{};
    view.active = view.hasDisplay = view.installed = true;
    view.size = view.effectiveSize = 1;
    view.fps = view.effectiveFps = defaultFps;
    view.device = L"private-test-value";
    view.status = view.measured = view.notice = view.privacyName = view.device;
    view.screens.push_back({nullptr, {0, 0, 1920, 1080}, view.device, 60, true});
    view.host = {2, 1, 0, Server::Other, true, 999, 400};
    auto info = diagnosticSummary(view, 151);
    require(info.find(view.device) == info.npos && info.find(L"999") == info.npos &&
            info.find(L"15.1 Hz") != info.npos && info.find(L"1920×1080") != info.npos &&
            info.find(L"直连 1，中转 0，路径未知 1") != info.npos, "diagnostic summary fields");
    Paints counts;
    unsigned reads{};
    int action = 0;
    int startupClicks = 0;
    int cursorClicks = 0;
    Panel panel([&] { ++reads; return view; }, [&](const PanelChoice& c) {
        action = c.control;
        if (c.control == IDC_STARTUP) { ++startupClicks; view.startup = c.value != 0; }
        if (c.control == IDC_PRIVACY_CURSOR) { ++cursorClicks; view.hideCursor = c.value != 0; }
    }, rate);
    require(panel.open(), "cannot open the panel");
    const auto w = panel.window();
    counts.rate = GetDlgItem(w, IDC_RATE);
    auto attach = [&](HWND observed) {
        require(!!SetWindowSubclass(observed, observe, 2, reinterpret_cast<DWORD_PTR>(&counts)),
                "cannot observe window messages");
    };
    attach(w);
    for (auto child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) attach(child);
    auto click = [&](int id) { SendDlgItemMessageW(w, id, BM_CLICK, 0, 0); };
    auto expectRate = [&](const wchar_t* expected) {
        wchar_t text[32]{};
        GetWindowTextW(counts.rate, text, ARRAYSIZE(text));
        require(std::wstring(text) == expected, "stale refresh rate caption");
    };

    flush(w);
    require(IsWindowVisible(GetDlgItem(w, IDC_PAUSE)) && IsWindowVisible(GetDlgItem(w, IDC_QUICK_PRIVACY)) &&
            !IsWindowVisible(GetDlgItem(w, IDC_PRIVACY_THUMB)), "overview action visibility");
    click(IDC_PAUSE);
    require(action == IDC_PAUSE, "pause action missing");
    click(IDC_QUICK_PRIVACY);
    require(action == IDC_PRIVACY_ACTION, "overview privacy action missing");
    flush(w); // Complete the button focus repaints before counting timer-driven paints.
    counts.ratePaints = counts.otherPaints = 0;
    for (int i = 0; i < 8; ++i) {
        ++rate;
        SendMessageW(w, WM_TIMER, 1, 0);
    }
    expectRate(L"15.8 Hz");
    require(!counts.immediateRateDraws, "the label painted inside WM_SETTEXT");
    flush(w);
    require(counts.ratePaints == 1 && !counts.otherPaints, "rate updates did not coalesce into one label paint");

    click(IDC_SETTINGS);
    flush(w);
    auto switchWindow = GetDlgItem(w, IDC_STARTUP);
    auto bounds = [&](int id) {
        RECT rect{};
        GetWindowRect(GetDlgItem(w, id), &rect);
        MapWindowPoints(nullptr, w, reinterpret_cast<POINT*>(&rect), 2);
        return rect;
    };
    auto tap = [&](LONG x, LONG y) {
        POINT point{x,y};
        auto hit = ChildWindowFromPointEx(w, point, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED);
        require(hit != nullptr, "test click outside the panel");
        MapWindowPoints(w, hit, &point, 1);
        SendMessageW(hit, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(point.x, point.y));
        SendMessageW(hit, WM_LBUTTONUP, 0, MAKELPARAM(point.x, point.y));
        return hit;
    };
    const auto label = bounds(IDC_STARTUP_LABEL), sw = bounds(IDC_STARTUP);
    const auto cy = (sw.top + sw.bottom) / 2;
    require(tap((label.left + label.right) / 2, cy) != switchWindow &&
            tap(sw.left - 1, cy) != switchWindow && !startupClicks, "startup row toggled outside its switch");
    require(tap((sw.left + sw.right) / 2, cy) == switchWindow && startupClicks == 1 && view.startup,
            "clicking the painted switch failed");
    SetFocus(switchWindow);
    SendMessageW(switchWindow, WM_KEYDOWN, VK_SPACE, 0);
    SendMessageW(switchWindow, WM_KEYUP, VK_SPACE, 0);
    require(startupClicks == 2 && !view.startup, "keyboard activation of startup switch failed");
    require(!IsWindowVisible(GetDlgItem(w, IDC_PRIVACY_PICK)), "privacy controls leaked into frame settings");
    click(IDC_PRIVACY_PAGE);
    require(IsWindowVisible(GetDlgItem(w, IDC_PRIVACY_ACTION)) && !IsWindowVisible(GetDlgItem(w, IDC_STARTUP)) &&
            !IsWindowVisible(GetDlgItem(w, IDC_RATE)), "privacy page controls");
    require(GetWindowTextLengthW(GetDlgItem(w, IDC_FEEDBACK)) == 0, "frame feedback leaked into privacy controls");
    view.privacyState = PrivacyState::Session;
    panel.refresh();
    const auto cursor = bounds(IDC_PRIVACY_CURSOR), cursorLabel = bounds(IDC_PRIVACY_CURSOR_LABEL);
    auto cursorSwitch = GetDlgItem(w, IDC_PRIVACY_CURSOR);
    const auto middleY = (cursor.top + cursor.bottom) / 2;
    require(IsWindowVisible(cursorSwitch) && IsWindowEnabled(cursorSwitch) &&
            !IsWindowEnabled(GetDlgItem(w, IDC_PRIVACY_INPUT)), "live cursor switch availability");
    require(tap((cursorLabel.left + cursorLabel.right) / 2, middleY) != cursorSwitch && cursorClicks == 0 &&
            tap((cursor.left + cursor.right) / 2, middleY) == cursorSwitch && cursorClicks == 1 && view.hideCursor,
            "cursor switch hit area or command");
    click(IDC_PRIVACY_CURSOR);
    require(!view.hideCursor && cursorClicks == 2, "cursor switch could not restore the pointer");
    view.privacyState = PrivacyState::Off;
    panel.refresh();
    require(IsWindowVisible(GetDlgItem(w, IDC_PRIVACY_THUMB)) && !IsWindowEnabled(GetDlgItem(w, IDC_PRIVACY_RESET)),
            "default privacy controls");
    click(IDC_PRIVACY_PICK);
    require(action == IDC_PRIVACY_PICK, "image picker action");
    click(IDC_PRIVACY_PREVIEW);
    require(action == IDC_PRIVACY_PREVIEW, "privacy preview action");
    click(IDC_SETTINGS);
    require(IsWindowVisible(GetDlgItem(w, IDC_IDENTIFY)) && IsWindowVisible(GetDlgItem(w, IDC_DIAGNOSTICS)),
            "settings tools missing");
    click(IDC_IDENTIFY);
    require(action == IDC_IDENTIFY, "identify button did not dispatch");
    click(IDC_DIAGNOSTICS);
    require(action == IDC_DIAGNOSTICS, "diagnostics button did not dispatch");
    view.hasDisplay = false;
    panel.refresh();
    require(!IsWindowEnabled(GetDlgItem(w, IDC_IDENTIFY)) && IsWindowEnabled(GetDlgItem(w, IDC_DIAGNOSTICS)),
            "offline display tool states");
    view.hasDisplay = true;
    panel.refresh();
    flush(w);
    counts.hiddenWrites = counts.otherPaints = counts.ratePaints = 0;
    rate = 299;
    panel.refresh();
    SendMessageW(w, WM_TIMER, 1, 0); // A queued tick can arrive after leaving the overview.
    flush(w);
    require(!counts.hiddenWrites && !counts.otherPaints && !counts.ratePaints, "a hidden metric updated or settings repainted");
    const auto previousReads = reads;
    click(IDC_SETTINGS);
    require(reads == previousReads, "reselecting the current page rebuilt it");
    SendMessageW(w, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"Environment"));
    require(reads == previousReads, "an unrelated setting change refreshed the page");

    view.fps = 30;
    panel.refresh();
    require(IsDlgButtonChecked(w, IDC_FPS_30) == BST_CHECKED, "new target selection was not reflected");
    click(IDC_OVERVIEW);
    flush(w);
    expectRate(L"29.9 Hz");
    SendMessageW(w, WM_CLOSE, 0, 0);
    require(panel.open(), "cannot reopen the panel");
    rate = 301;
    SendMessageW(panel.window(), WM_TIMER, 1, 0);
    wchar_t reopened[32]{};
    GetDlgItemTextW(panel.window(), IDC_RATE, reopened, ARRAYSIZE(reopened));
    require(std::wstring(reopened) == L"30.1 Hz", "refresh timer did not resume after reopening");
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && !wcscmp(argv[1], L"--privacy-guard")) {
        STARTUPINFOW startup{};
        GetStartupInfoW(&startup);
        if (!(startup.dwFlags & STARTF_FORCEOFFFEEDBACK)) return 4;
        return runPrivacyGuard(argc, argv);
    }
    const auto original = GetThreadDesktop(GetCurrentThreadId());
    auto name = L"FrameKeeperPaintTest-" + std::to_wstring(GetCurrentProcessId());
    const auto desk = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) {
        if (desk) CloseDesktop(desk);
        std::cerr << "Cannot create a private test desktop.\n";
        return 2;
    }
    int result = 0;
    try {
        testPrivacyInput();
        testCtrlEscape();
        testExitNotices();
        testBlackDefault();
        testPanel();
        testPrivacyLifetime();
        std::cout << "Panel, startup switch and privacy screen regressions passed.\n";
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        result = 1;
    }
    SetThreadDesktop(original);
    CloseDesktop(desk);
    return result;
}
