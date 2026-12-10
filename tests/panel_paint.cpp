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

void testPanel() {
    std::atomic<int> rate{150};
    PanelView view{};
    view.active = view.hasDisplay = true;
    view.size = view.effectiveSize = 1;
    view.fps = view.effectiveFps = defaultFps;
    view.device = L"private-test-value";
    view.status = view.measured = view.notice = view.device;
    view.screens.push_back({nullptr, {0, 0, 1920, 1080}, view.device, 60, true});
    view.host = {2, 1, 0, Server::Other, true, 999, 400};
    auto info = diagnosticSummary(view, 151);
    require(info.find(view.device) == info.npos && info.find(L"999") == info.npos &&
            info.find(L"15.1 Hz") != info.npos && info.find(L"1920×1080") != info.npos &&
            info.find(L"直连 1，中转 0，路径未知 1") != info.npos, "diagnostic summary fields");
    Paints counts;
    unsigned reads{};
    int action = 0;
    Panel panel([&] { ++reads; return view; }, [&](const PanelChoice& c) { action = c.control; }, rate);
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

int main() {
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
        testPanel();
        std::cout << "Panel repaint and page-switch regressions passed.\n";
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        result = 1;
    }
    SetThreadDesktop(original);
    CloseDesktop(desk);
    return result;
}
