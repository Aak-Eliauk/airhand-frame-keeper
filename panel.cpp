#include "panel.h"
#include "update.h"
#include <iterator>

#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
constexpr UINT rebuildFonts = WM_APP + 30;
constexpr auto ink = RGB(37, 42, 44), muted = RGB(85, 95, 99), line = RGB(218, 223, 222);
constexpr auto side = RGB(244, 246, 245), paper = RGB(255, 255, 255), green = RGB(28, 127, 105);
RECT units(HWND w, int x, int y, int right, int bottom) {
    RECT rect{x, y, right, bottom};
    MapDialogRect(w, &rect);
    return rect;
}
void fill(HDC dc, RECT r, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void rounded(HDC dc, RECT r, int radius, COLORREF edge, COLORREF face) {
    const auto pen = SelectObject(dc, GetStockObject(DC_PEN));
    const auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCPenColor(dc, edge);
    SetDCBrushColor(dc, face);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, brush);
    SelectObject(dc, pen);
}
void caption(HWND w, int id, const std::wstring& text) {
    wchar_t current[512]{};
    GetDlgItemTextW(w, id, current, ARRAYSIZE(current));
    if (text != current) SetDlgItemTextW(w, id, text.c_str());
}
void add(HWND w, int id, const std::wstring& text) {
    SendDlgItemMessageW(w, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
}
void selectIndex(HWND w, int id, int index) {
    if (SendDlgItemMessageW(w, id, CB_GETCURSEL, 0, 0) != index)
        SendDlgItemMessageW(w, id, CB_SETCURSEL, index, 0);
}
std::wstring monitorLabel(const Display& d) {
    const auto suffix = d.name.rfind(L"DISPLAY");
    auto label = suffix == std::wstring::npos ? d.name : L"显示器 " + d.name.substr(suffix + 7);
    return label + (d.primary ? L"（主）" : L"") + L"  " +
        std::to_wstring(d.bounds.right-d.bounds.left) + L" × " + std::to_wstring(d.bounds.bottom-d.bounds.top) +
        L"  " + std::to_wstring(d.refresh) + L" Hz";
}
}

Panel::~Panel() { if (dialog) DestroyWindow(dialog); }
bool Panel::open() {
    if (!dialog && !CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_KEEPER),
        nullptr, proc, reinterpret_cast<LPARAM>(this))) return false;
    ShowWindow(dialog, IsIconic(dialog) ? SW_RESTORE : SW_SHOW);
    timer();
    SetForegroundWindow(GetLastActivePopup(dialog));
    return true;
}
INT_PTR CALLBACK Panel::proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<Panel*>(GetWindowLongPtrW(w, DWLP_USER));
    if (msg == WM_INITDIALOG) {
        self = reinterpret_cast<Panel*>(lp);
        self->dialog = w;
        SetWindowLongPtrW(w, DWLP_USER, lp);
    }
    return self ? self->handle(msg, wp, lp) : FALSE;
}
void Panel::clearFonts() {
    for (auto f : {headingFont, mediumFont, metricFont}) if (f) DeleteObject(f);
    headingFont = mediumFont = metricFont = nullptr;
}
void Panel::fonts() {
    LOGFONTW face{};
    auto base = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
    if (!GetObjectW(base, sizeof face, &face)) return;
    auto make = [&](int points, int weight) {
        face.lfHeight = -MulDiv(points, GetDpiForWindow(dialog), 72);
        face.lfWeight = weight;
        return CreateFontIndirectW(&face);
    };
    auto oldHeading = headingFont, oldMedium = mediumFont, oldMetric = metricFont;
    headingFont = make(17, FW_SEMIBOLD);
    mediumFont = make(11, FW_SEMIBOLD);
    metricFont = make(16, FW_SEMIBOLD);
    for (int id : {IDC_HEADING, IDC_BRAND, IDC_STATE, IDC_TARGET, IDC_RATE}) {
        const auto font = id == IDC_HEADING ? headingFont : id == IDC_TARGET || id == IDC_RATE ? metricFont : mediumFont;
        SendDlgItemMessageW(dialog, id, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : base), TRUE);
    }
    for (auto f : {oldHeading, oldMedium, oldMetric}) if (f) DeleteObject(f);
}
void Panel::palette() {
    HIGHCONTRASTW pref{sizeof pref};
    highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof pref, &pref, 0) && (pref.dwFlags & HCF_HIGHCONTRASTON);
}
COLORREF Panel::background(bool rail) const {
    return highContrast ? GetSysColor(COLOR_WINDOW) : rail ? side : paper;
}
void Panel::paint(HDC dc) {
    RECT client{};
    GetClientRect(dialog, &client);
    fill(dc, client, background(false));
    RECT rail = units(dialog, 0, 0, 96, 232);
    rail.bottom = client.bottom;
    fill(dc, rail, background(true));
    const auto edge = highContrast ? GetSysColor(COLOR_WINDOWTEXT) : line;
    fill(dc, {rail.right-1, 0, rail.right, client.bottom}, edge);
    const int radius = MulDiv(14, GetDpiForWindow(dialog), 96);
    if (settings) {
        auto rule = units(dialog, 114, 154, 407, 155);
        rule.bottom = rule.top + 1;
        fill(dc, rule, edge);
    } else {
        rounded(dc, units(dialog, 113, 43, 409, 154), radius, edge, background(false));
        auto rule = units(dialog, 126, 103, 396, 104);
        rule.bottom = rule.top + 1;
        fill(dc, rule, edge);
        auto dot = units(dialog, 126, 58, 131, 63);
        dot.bottom = dot.top + dot.right - dot.left;
        const auto color = highContrast ? edge : active ? green : muted;
        rounded(dc, dot, radius, color, color);
    }
}
void Panel::navigation(const DRAWITEMSTRUCT& d) {
    const auto dc = d.hDC;
    const int scale = GetDpiForWindow(dialog);
    auto px = [scale](int n){ return MulDiv(n, scale, 96); };
    bool overview = d.CtlID == IDC_OVERVIEW;
    bool selected = overview != settings;
    auto face = background(true);
    auto text = highContrast ? GetSysColor(COLOR_WINDOWTEXT) : ink;
    fill(dc, d.rcItem, face);
    if (selected || (d.itemState & ODS_SELECTED)) {
        face = highContrast ? GetSysColor(COLOR_HIGHLIGHT) : RGB(223, 231, 227);
        if (highContrast) text = GetSysColor(COLOR_HIGHLIGHTTEXT);
        rounded(dc, d.rcItem, px(10), face, face);
    }
    const int x = d.rcItem.left + px(10), y = (d.rcItem.top+d.rcItem.bottom)/2;
    for (int i = 0; i < 2; ++i) {
        const int top = y + px(i ? 2 : -6);
        if (overview) {
            for (int j = 0; j < 2; ++j)
                rounded(dc, {x+px(8*j), top, x+px(8*j+6), top+px(6)}, px(2), text, face);
        } else {
            fill(dc, {x, top+px(2), x+px(15), top+px(3)}, text);
            int knob = x+px(i ? 9 : 3);
            rounded(dc, {knob, top, knob+px(4), top+px(5)}, px(3), text, text);
        }
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, text);
    auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(d.hwndItem, WM_GETFONT, 0, 0)));
    RECT label = d.rcItem;
    label.left = x + px(25);
    DrawTextW(dc, overview ? L"概览" : L"设置", -1, &label, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    SelectObject(dc, old);
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT)) {
        auto focus = d.rcItem;
        InflateRect(&focus, -px(3), -px(3));
        DrawFocusRect(dc, &focus);
    }
}
void Panel::timer() {
    if (!settings && active && IsWindowVisible(dialog) && !IsIconic(dialog)) SetTimer(dialog, 1, 1000, nullptr);
    else KillTimer(dialog, 1);
}
void Panel::refreshRate() {
    wchar_t text[40]{};
    if (active) swprintf_s(text, L"%.1f Hz", rate.load()/10.0);
    caption(dialog, IDC_RATE, active ? text : L"—");
}
void Panel::selectPage(bool next) {
    settings = next;
    for (int id = IDC_STATE; id <= IDC_SAVER; ++id)
        ShowWindow(GetDlgItem(dialog, id), !settings && (id != IDC_SAVER || availableSaver) ? SW_SHOW : SW_HIDE);
    for (int id = IDC_MODE_LABEL; id <= IDC_FEEDBACK; ++id)
        ShowWindow(GetDlgItem(dialog, id), settings ? SW_SHOW : SW_HIDE);
    caption(dialog, IDC_HEADING, settings ? L"设置" : L"会话概览");
    InvalidateRect(dialog, nullptr, TRUE);
    InvalidateRect(GetDlgItem(dialog, IDC_OVERVIEW), nullptr, TRUE);
    InvalidateRect(GetDlgItem(dialog, IDC_SETTINGS), nullptr, TRUE);
    refresh();
}
void Panel::refresh() {
    if (!dialog) return;
    const auto v = read();
    auto previousActive = active;
    active = v.active;
    availableSaver = v.policy == Traffic::LimitedRelay || v.policy == Traffic::OtherRelay;
    group = v.host.sessionGroup;
    const auto state = v.renderError ? L"补帧出错" : v.mode == Mode::Paused ? L"补帧已暂停" :
        !v.hasDisplay ? L"等待显示器" : active ? L"正在补帧" : L"等待远控连接";
    caption(dialog, IDC_STATE, state);
    auto route = v.status;
    if (v.host.desktops > 0) {
        route += L"\r\n会话 " + std::to_wstring(v.host.desktops) + L"  ·  直连 " + std::to_wstring(v.host.direct) +
            L"  /  中转 " + std::to_wstring(v.host.relay) + L"  /  未知 " +
            std::to_wstring(v.host.desktops-v.host.direct-v.host.relay);
        route += v.host.server == Server::UpstreamDefault ? L"  ·  默认服务" :
            v.host.server == Server::Other ? L"  ·  其他服务" : L"  ·  服务未知";
        if (!v.host.observing) route += L"（路径事件暂不可用）";
    }
    caption(dialog, IDC_ROUTE, route);
    caption(dialog, IDC_TARGET_LABEL, active ? L"生效补帧  ·  " + std::to_wstring(v.effectiveSize) + L"×" + std::to_wstring(v.effectiveSize) : L"生效补帧");
    caption(dialog, IDC_TARGET, active ? std::to_wstring(v.effectiveFps) + L" FPS" : L"—");
    refreshRate();
    caption(dialog, IDC_MEASURE, v.measuring ? L"测量中…" : L"测量像素变化");
    EnableWindow(GetDlgItem(dialog, IDC_MEASURE), active && !v.measuring);
    caption(dialog, IDC_RESULT, !v.measured.empty() ? v.measured : v.measuring ? L"正在采样，约 6 秒" :
        active ? L"采样时间 6 秒" : L"开始补帧后可测量");
    ShowWindow(GetDlgItem(dialog, IDC_SAVER), !settings && availableSaver ? SW_SHOW : SW_HIDE);
    CheckDlgButton(dialog, IDC_SAVER, v.policy == Traffic::LimitedRelay ? BST_CHECKED : BST_UNCHECKED);
    selectIndex(dialog, IDC_MODE, static_cast<int>(v.mode));
    selectIndex(dialog, IDC_PIXEL_SIZE, static_cast<int>(std::find(std::begin(markerSizes), std::end(markerSizes), v.size)-std::begin(markerSizes)));
    selectIndex(dialog, IDC_FPS, static_cast<int>(std::find(std::begin(markerRates), std::end(markerRates), v.fps)-std::begin(markerRates)));
    std::vector<std::wstring> names{L""}, labels{L"跟随主显示器"};
    for (const auto& screen : v.screens) { names.push_back(screen.name); labels.push_back(monitorLabel(screen)); }
    if (std::find(names.begin(), names.end(), v.device) == names.end()) {
        names.push_back(v.device);
        labels.push_back(v.device + L"（离线）");
    }
    if (names != displayNames || labels != displayLabels) {
        SendDlgItemMessageW(dialog, IDC_DISPLAY, CB_RESETCONTENT, 0, 0);
        for (const auto& label : labels) add(dialog, IDC_DISPLAY, label);
        displayNames = std::move(names);
        displayLabels = std::move(labels);
    }
    selectIndex(dialog, IDC_DISPLAY, static_cast<int>(std::find(displayNames.begin(), displayNames.end(), v.device)-displayNames.begin()));
    caption(dialog, IDC_STARTUP, v.installed ? L"登录 Windows 时启动" : L"登录 Windows 时启动（安装版可用）");
    EnableWindow(GetDlgItem(dialog, IDC_STARTUP), v.installed);
    CheckDlgButton(dialog, IDC_STARTUP, v.startup ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(dialog, IDC_UPDATE), !v.updating);
    caption(dialog, IDC_UPDATE, v.updating ? L"正在访问 GitHub…" : L"检查 GitHub 更新");
    caption(dialog, IDC_FEEDBACK, v.notice);
    if (previousActive != active) InvalidateRect(dialog, nullptr, FALSE);
    timer();
}
void Panel::selectControl(int id) {
    PanelChoice choice{id};
    int index = static_cast<int>(SendDlgItemMessageW(dialog, id, CB_GETCURSEL, 0, 0));
    if (index < 0) return;
    if (id == IDC_MODE && index < 3) choice.value = index;
    else if (id == IDC_PIXEL_SIZE && index < static_cast<int>(std::size(markerSizes))) choice.value = markerSizes[index];
    else if (id == IDC_FPS && index < static_cast<int>(std::size(markerRates))) choice.value = markerRates[index];
    else if (id == IDC_DISPLAY && static_cast<size_t>(index) < displayNames.size()) choice.device = displayNames[index];
    else return;
    change(choice);
}
INT_PTR Panel::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG: {
        const auto title = L"AirHand Frame Keeper v" + std::wstring(updates::version);
        SetWindowTextW(dialog, title.c_str());
        caption(dialog, IDC_VERSION, L"v" + std::wstring(updates::version));
        auto icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        SendMessageW(dialog, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(dialog, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        for (auto mode : {L"随远控会话自动启停", L"手动持续启用", L"暂停"}) add(dialog, IDC_MODE, mode);
        for (int fps : markerRates) add(dialog, IDC_FPS, std::to_wstring(fps) + L" FPS");
        for (int size : markerSizes) add(dialog, IDC_PIXEL_SIZE, std::to_wstring(size) + L" × " + std::to_wstring(size));
        palette();
        fonts();
        selectPage(settings);
        SetFocus(GetDlgItem(dialog, settings ? IDC_SETTINGS : IDC_OVERVIEW));
        return FALSE;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        if (id == IDCANCEL) { DestroyWindow(dialog); return TRUE; }
        if (HIWORD(wp) == CBN_SELCHANGE) { selectControl(id); return TRUE; }
        if (HIWORD(wp) != BN_CLICKED) break;
        if (id == IDC_OVERVIEW || id == IDC_SETTINGS) selectPage(id == IDC_SETTINGS);
        else if (id == IDC_MEASURE || id == IDC_UPDATE) change({id});
        else if (id == IDC_STARTUP || id == IDC_SAVER) change({id, IsDlgButtonChecked(dialog, id) == BST_CHECKED, {}, group});
        else break;
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT p{};
        auto dc = BeginPaint(dialog, &p);
        paint(dc);
        EndPaint(dialog, &p);
        return TRUE;
    }
    case WM_ERASEBKGND: paint(reinterpret_cast<HDC>(wp)); return TRUE;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        const bool rail = id == IDC_BRAND || id == IDC_VERSION;
        const bool secondary = id == IDC_VERSION || id == IDC_ROUTE || id == IDC_RESULT || id == IDC_RATE_LABEL || id == IDC_TARGET_LABEL;
        auto dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, highContrast ? GetSysColor(COLOR_WINDOWTEXT) : secondary ? muted : ink);
        SetBkColor(dc, background(rail));
        SetDCBrushColor(dc, background(rail));
        return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
    }
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (item.CtlID != IDC_OVERVIEW && item.CtlID != IDC_SETTINGS) break;
        navigation(item);
        return TRUE;
    }
    case WM_TIMER: if (wp == 1) { refreshRate(); return TRUE; } break;
    case WM_SHOWWINDOW: case WM_SIZE: timer(); break;
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE) refresh(); break;
    case WM_DPICHANGED: PostMessageW(dialog, rebuildFonts, 0, 0); break;
    case rebuildFonts: fonts(); return TRUE;
    case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE: palette(); InvalidateRect(dialog, nullptr, TRUE); break;
    case WM_CLOSE: DestroyWindow(dialog); return TRUE;
    case WM_NCDESTROY:
        KillTimer(dialog, 1);
        clearFonts();
        displayNames.clear();
        displayLabels.clear();
        dialog = nullptr;
        break;
    }
    return FALSE;
}
