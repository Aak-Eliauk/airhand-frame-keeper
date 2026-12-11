#include "panel.h"
#include "update.h"
#include <dwmapi.h>
#include <gdiplus.h>
#include <iterator>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(                                                                                                 \
    linker,                                                                                                      \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
using namespace Gdiplus;
constexpr UINT rebuildFonts = WM_APP + 30;
struct Theme {
    COLORREF page, rail, ink, muted, edge, track, selected, onSelected, card, onCard, subCard, cardEdge, live,
        idle;
};
Theme theme(bool dark, bool contrast) {
    if (contrast) {
        auto bg = GetSysColor(COLOR_WINDOW), fg = GetSysColor(COLOR_WINDOWTEXT);
        auto hi = GetSysColor(COLOR_HIGHLIGHT), on = GetSysColor(COLOR_HIGHLIGHTTEXT);
        return {bg, bg, fg, fg, fg, bg, hi, on, bg, fg, fg, fg, hi, fg};
    }
    if (dark) {
        return {RGB(23, 25, 27),    RGB(18, 20, 22),    RGB(240, 242, 242), RGB(175, 181, 183),
                RGB(61, 66, 69),    RGB(43, 47, 49),    RGB(221, 230, 225), RGB(27, 33, 31),
                RGB(36, 44, 42),    RGB(240, 246, 243), RGB(182, 197, 190), RGB(69, 83, 76),
                RGB(111, 222, 174), RGB(233, 191, 114)};
    }
    return {RGB(252, 252, 251), RGB(242, 243, 242), RGB(36, 41, 39),    RGB(92, 101, 97),  RGB(216, 221, 218),
            RGB(235, 238, 236), RGB(38, 46, 42),    RGB(249, 251, 250), RGB(35, 43, 40),   RGB(247, 250, 248),
            RGB(183, 199, 190), RGB(67, 80, 73),    RGB(109, 221, 168), RGB(235, 194, 120)};
}
RECT units(HWND w, int l, int t, int r, int b) {
    RECT box{l, t, r, b};
    MapDialogRect(w, &box);
    return box;
}
Color color(COLORREF c) {
    return Color(255, GetRValue(c), GetGValue(c), GetBValue(c));
}
void fill(HDC dc, RECT r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void roundBox(Graphics& g, RECT rc, float radius, COLORREF face, COLORREF edge) {
    const float x = rc.left + .5f, y = rc.top + .5f, w = static_cast<float>(rc.right - rc.left - 1),
                h = static_cast<float>(rc.bottom - rc.top - 1);
    if (w <= 0 || h <= 0) {
        return;
    }
    const float d = (std::min)({2 * radius, w, h});
    GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush brush(color(face));
    g.FillPath(&brush, &path);
    if (edge != face) {
        Pen pen(color(edge));
        g.DrawPath(&pen, &path);
    }
}
void glyph(Graphics& g, int kind, float x, float y, float s, COLORREF tint) {
    auto state = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(s / 20.f, s / 20.f);
    Pen pen(color(tint), 1.5f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    if (kind == IDC_OVERVIEW) {
        g.DrawRectangle(&pen, 2.f, 2.f, 6.f, 6.f);
        g.DrawRectangle(&pen, 12.f, 2.f, 6.f, 6.f);
        g.DrawRectangle(&pen, 2.f, 12.f, 6.f, 6.f);
        g.DrawRectangle(&pen, 12.f, 12.f, 6.f, 6.f);
    } else if (kind == IDC_SETTINGS) {
        g.DrawLine(&pen, 2.f, 5.f, 7.f, 5.f);
        g.DrawEllipse(&pen, 7.f, 2.5f, 5.f, 5.f);
        g.DrawLine(&pen, 12.f, 5.f, 18.f, 5.f);
        g.DrawLine(&pen, 2.f, 15.f, 4.f, 15.f);
        g.DrawEllipse(&pen, 4.f, 12.5f, 5.f, 5.f);
        g.DrawLine(&pen, 9.f, 15.f, 18.f, 15.f);
    } else if (kind == IDC_UPDATE) {
        g.DrawArc(&pen, 3.f, 3.f, 14.f, 14.f, -155.f, 279.f);
        g.DrawLine(&pen, 2.f, 3.f, 2.f, 8.f);
        g.DrawLine(&pen, 2.f, 8.f, 7.f, 8.f);
    } else {
        g.DrawRectangle(&pen, 1.5f, 3.f, 17.f, 11.f);
        g.DrawLine(&pen, 10.f, 15.f, 10.f, 17.5f);
        g.DrawLine(&pen, 6.f, 18.f, 14.f, 18.f);
    }
    g.Restore(state);
}
void label(HDC dc, RECT r, const wchar_t* text, HFONT f, COLORREF c, UINT align = DT_LEFT) {
    auto old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, text, -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}
void caption(HWND w, int id, const std::wstring& s) {
    wchar_t old[512]{};
    GetDlgItemTextW(w, id, old, ARRAYSIZE(old));
    if (s != old) {
        SetDlgItemTextW(w, id, s.c_str());
    }
}
void checked(HWND w, int id, bool value) {
    const UINT state = value ? BST_CHECKED : BST_UNCHECKED;
    if (IsDlgButtonChecked(w, id) != state) {
        CheckDlgButton(w, id, state);
    }
}
// Applying the page layout must not expose the background between overlapping controls.
void showOnPage(HWND dialog, int id, bool show) {
    auto child = GetDlgItem(dialog, id);
    if (((GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE) != 0) != show) {
        SetWindowPos(child, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOACTIVATE | SWP_NOREDRAW | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }
}
constexpr int formIds[]{IDC_MODE_LABEL,    IDC_MODE_AUTO, IDC_MODE_MANUAL, IDC_MODE_PAUSED,
                        IDC_DISPLAY_LABEL, IDC_DISPLAY,   IDC_FPS_LABEL,   IDC_FPS_15,
                        IDC_FPS_30,        IDC_FPS_60,    IDC_FPS_120,     IDC_PIXEL_SIZE_LABEL,
                        IDC_SIZE_ONE,      IDC_SIZE_FOUR, IDC_SIZE_EIGHT,  IDC_SIZE_SIXTEEN,
                        IDC_STARTUP_LABEL, IDC_STARTUP, IDC_UPDATE, IDC_FEEDBACK, IDC_IDENTIFY, IDC_DIAGNOSTICS,
                        IDC_PRIVACY_THUMB, IDC_PRIVACY_LABEL, IDC_PRIVACY_NAME, IDC_PRIVACY_PICK,
                        IDC_PRIVACY_RESET, IDC_PRIVACY_PREVIEW, IDC_PRIVACY_INPUT_LABEL, IDC_PRIVACY_INPUT,
                        IDC_PRIVACY_CURSOR_LABEL, IDC_PRIVACY_CURSOR};
LRESULT CALLBACK textProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (msg == WM_SETTEXT) {
        // The native text control otherwise paints synchronously inside WM_SETTEXT.
        const auto result = DefWindowProcW(w, msg, wp, lp);
        if (result) {
            InvalidateRect(w, nullptr, FALSE);
        }
        return result;
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(w, textProc, id);
    }
    return DefSubclassProc(w, msg, wp, lp);
}
bool segment(int id) {
    return (id >= IDC_MODE_AUTO && id <= IDC_MODE_PAUSED) || (id >= IDC_FPS_15 && id <= IDC_FPS_120) ||
           (id >= IDC_SIZE_ONE && id <= IDC_SIZE_SIXTEEN);
}
std::wstring screenLabel(const Display& d) {
    const auto suffix = d.name.rfind(L"DISPLAY");
    auto name = suffix == std::wstring::npos ? d.name : L"显示器 " + d.name.substr(suffix + 7);
    return name + (d.primary ? L"（主屏）" : L"") + L"  " + std::to_wstring(d.bounds.right - d.bounds.left) +
           L" × " + std::to_wstring(d.bounds.bottom - d.bounds.top) + L"  ·  " + std::to_wstring(d.refresh) +
           L" Hz";
}
} // namespace
std::vector<DisplayChoice> displayChoices(const std::vector<Display>& screens, const std::wstring& selected) {
    std::vector<DisplayChoice> options{{L"", L"跟随主显示器"}};
    bool found = selected.empty();
    for (const auto& d : screens) {
        options.push_back({d.name, screenLabel(d)});
        found |= d.name == selected;
    }
    if (!found) {
        options.push_back({selected, selected + L"（离线）"});
    }
    return options;
}
void menuChoice(HMENU menu, UINT id, const std::wstring& text, bool check) {
    MENUITEMINFOW item{sizeof item};
    item.fMask = MIIM_ID | MIIM_STATE | MIIM_FTYPE | MIIM_STRING;
    item.fType = MFT_STRING | MFT_RADIOCHECK;
    item.fState = check ? MFS_CHECKED : MFS_UNCHECKED;
    item.wID = id;
    item.dwTypeData = const_cast<wchar_t*>(text.c_str());
    InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &item);
}
Panel::~Panel() {
    if (dialog) {
        DestroyWindow(dialog);
    }
}
bool Panel::open() {
    if (!dialog) {
        GdiplusStartupInput input;
        if (GdiplusStartup(&graphicsToken, &input, nullptr) != Ok) {
            return false;
        }
        if (!CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_KEEPER), nullptr, proc,
                                reinterpret_cast<LPARAM>(this))) {
            if (graphicsToken) {
                GdiplusShutdown(graphicsToken);
            }
            graphicsToken = 0;
            return false;
        }
    }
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
    for (auto f : {headingFont, mediumFont, metricFont, smallFont}) {
        if (f) {
            DeleteObject(f);
        }
    }
    headingFont = mediumFont = metricFont = smallFont = nullptr;
}
void Panel::fonts() {
    auto base = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
    LOGFONTW face{};
    if (!GetObjectW(base, sizeof face, &face)) {
        return;
    }
    HFONT old[]{headingFont, mediumFont, metricFont, smallFont};
    auto make = [&](int pts, int weight, const wchar_t* family) {
        face.lfHeight = -MulDiv(pts, GetDpiForWindow(dialog), 72);
        face.lfWeight = weight;
        wcscpy_s(face.lfFaceName, family);
        return CreateFontIndirectW(&face);
    };
    headingFont = make(17, FW_SEMIBOLD, L"Microsoft YaHei UI");
    mediumFont = make(11, FW_SEMIBOLD, L"Microsoft YaHei UI");
    metricFont = make(22, FW_SEMIBOLD, L"Segoe UI");
    smallFont = make(8, FW_NORMAL, L"Microsoft YaHei UI");
    for (int id : {IDC_HEADING, IDC_STATE, IDC_TARGET, IDC_RATE, IDC_VERSION, IDC_TARGET_LABEL, IDC_RATE_LABEL}) {
        auto f = id == IDC_HEADING                    ? headingFont
                 : id == IDC_STATE                    ? mediumFont
                 : id == IDC_TARGET || id == IDC_RATE ? metricFont
                                                      : smallFont;
        SendDlgItemMessageW(dialog, id, WM_SETFONT, reinterpret_cast<WPARAM>(f ? f : base), TRUE);
    }
    for (auto f : old) {
        if (f) {
            DeleteObject(f);
        }
    }
}
bool Panel::palette(bool force) {
    const bool wasDark = dark, wasHighContrast = highContrast;
    HIGHCONTRASTW pref{sizeof pref};
    highContrast =
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof pref, &pref, 0) && (pref.dwFlags & HCF_HIGHCONTRASTON);
    DWORD light = 1, bytes = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
    dark = !highContrast && !light;
    if (!force && wasDark == dark && wasHighContrast == highContrast) {
        return false;
    }
    BOOL darkCaption = dark;
    DwmSetWindowAttribute(dialog, 20, &darkCaption, sizeof darkCaption);
    return true;
}
void Panel::paint(HDC dc) {
    RECT clip{};
    if (GetClipBox(dc, &clip) == NULLREGION) {
        return;
    }
    auto t = theme(dark, highContrast);
    RECT client{};
    GetClientRect(dialog, &client);
    fill(dc, client, t.page);
    auto rail = units(dialog, 0, 0, 46, 215);
    rail.bottom = client.bottom;
    fill(dc, rail, t.rail);
    fill(dc, {rail.right - 1, 0, rail.right, client.bottom}, t.edge);
    const float scale = GetDpiForWindow(dialog) / 96.f;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    auto brand = units(dialog, 12, 13, 34, 33);
    roundBox(g, brand, 7 * scale, t.selected, t.selected);
    const float mark = (brand.bottom - brand.top) * .61f;
    glyph(g, IDC_DISPLAY, (brand.left + brand.right - mark) / 2, (brand.top + brand.bottom - mark) / 2, mark,
          t.onSelected);
    if (settings) {
        const auto rule = units(dialog, 61, 153, 353, 154);
        Pen pen(color(t.edge));
        g.DrawLine(&pen, Point(rule.left, rule.top), Point(rule.right, rule.top));
        return;
    }
    roundBox(g, units(dialog, 60, 42, 354, 144), 12 * scale, t.card, highContrast ? t.ink : t.card);
    auto separator = units(dialog, 73, 96, 341, 97);
    Pen divider(color(t.cardEdge));
    g.DrawLine(&divider, Point(separator.left, separator.top), Point(separator.right, separator.top));
    const auto dot = units(dialog, 73, 57, 78, 62);
    SolidBrush signal(color(statusDot));
    g.FillEllipse(&signal, Rect(dot.left, dot.top, dot.right - dot.left, dot.right - dot.left));
    const auto symbol = units(dialog, 62, 157, 79, 170);
    glyph(g, IDC_DISPLAY, (float)symbol.left, (float)symbol.top, (float)(symbol.bottom - symbol.top), t.muted);
}
LRESULT CALLBACK Panel::buttonProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    auto self = reinterpret_cast<Panel*>(data);
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(w, &ps);
        self->button(w, dc);
        EndPaint(w, &ps);
        return 0;
    }
    if (msg == WM_PRINTCLIENT) {
        self->button(w, reinterpret_cast<HDC>(wp));
        return 0;
    }
    if (msg == WM_ERASEBKGND) {
        return 1;
    }
    if (msg == WM_MOUSEMOVE && self->hot != w) {
        self->hot = w;
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, w, 0};
        TrackMouseEvent(&track);
        InvalidateRect(w, nullptr, FALSE);
    } else if (msg == WM_MOUSELEAVE && self->hot == w) {
        self->hot = nullptr;
        InvalidateRect(w, nullptr, FALSE);
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(w, buttonProc, id);
        return DefSubclassProc(w, msg, wp, lp);
    }
    const auto result = DefSubclassProc(w, msg, wp, lp);
    if (msg == BM_SETCHECK || msg == BM_SETSTATE || msg == WM_SETFOCUS || msg == WM_KILLFOCUS ||
        msg == WM_ENABLE || msg == WM_UPDATEUISTATE || msg == WM_SETTEXT) {
        InvalidateRect(w, nullptr, FALSE);
    }
    return result;
}
void Panel::button(HWND w, HDC dc) {
    const int id = GetDlgCtrlID(w);
    RECT r{};
    GetClientRect(w, &r);
    wchar_t text[280]{};
    GetWindowTextW(w, text, ARRAYSIZE(text));
    const bool nav = id == IDC_OVERVIEW || id == IDC_SETTINGS;
    const bool switchOnly = id == IDC_STARTUP || id == IDC_PRIVACY_INPUT || id == IDC_PRIVACY_CURSOR;
    const bool toggle = switchOnly || id == IDC_SAVER;
    const bool enabled = IsWindowEnabled(w) != FALSE;
    const bool checkedNow = SendMessageW(w, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool hover = hot == w && enabled, pressed = (SendMessageW(w, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
    const int dpi = GetDpiForWindow(w);
    auto px = [dpi](int n) { return MulDiv(n, dpi, 96); };
    auto t = theme(dark, highContrast);
    auto font = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
    RECT textBox = r;
    COLORREF tint = enabled ? t.ink : t.muted;
    UINT alignment = DT_CENTER;
    fill(dc, r, nav ? t.rail : t.page);
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        if (nav) {
            const bool selected = (id == IDC_SETTINGS) == settings;
            if (hover || selected) {
                roundBox(g, r, (float)px(8), selected ? t.track : t.page,
                         selected && highContrast ? t.ink : t.rail);
            }
            const int size = px(18), top = px(6);
            glyph(g, id, (r.right - size) / 2.f, (float)top, (float)size, selected ? t.ink : t.muted);
            textBox.top = top + size;
            textBox.bottom -= px(2);
            font = smallFont;
            tint = selected ? t.ink : t.muted;
        } else if (segment(id)) {
            const bool first = id == IDC_MODE_AUTO || id == IDC_FPS_15 || id == IDC_SIZE_ONE;
            const bool last = id == IDC_MODE_PAUSED || id == IDC_FPS_120 || id == IDC_SIZE_SIXTEEN;
            RECT track = r;
            if (!first) {
                track.left -= px(10);
            }
            if (!last) {
                track.right += px(10);
            }
            roundBox(g, track, (float)px(8), t.track, highContrast ? t.edge : t.track);
            RECT pill = r;
            InflateRect(&pill, -px(2), -px(2));
            if (checkedNow || hover || pressed) {
                auto bg = checkedNow ? t.selected : t.page;
                roundBox(g, pill, (float)px(6), bg, highContrast ? t.ink : bg);
            }
            if (checkedNow) {
                tint = t.onSelected;
            }
        } else if (toggle) {
            const RECT track = switchOnly ? r : RECT{r.right - px(34), (r.bottom - px(18)) / 2,
                                                             r.right - px(2), (r.bottom - px(18)) / 2 + px(18)};
            const int height = track.bottom - track.top;
            auto bg = checkedNow ? t.selected : t.track;
            roundBox(g, track, height / 2.f, bg, checkedNow ? t.selected : t.edge);
            const int d = height - 2 * px(3), x = checkedNow ? track.right - px(3) - d : track.left + px(3);
            SolidBrush knob(color(checkedNow ? t.onSelected : t.muted));
            g.FillEllipse(&knob, x, track.top + px(3), d, d);
            alignment = DT_LEFT;
            textBox.right = track.left - px(10);
        } else {
            const bool monitor = id == IDC_DISPLAY;
            const bool solid = id == IDC_MEASURE && enabled;
            auto face = solid ? t.selected : hover || pressed ? t.track : t.page;
            roundBox(g, r, (float)px(8), face, solid ? t.selected : t.edge);
            tint = solid ? t.onSelected : tint;
            if (monitor) {
                const int size = px(15);
                glyph(g, IDC_DISPLAY, (float)px(10), (r.bottom - size) / 2.f, (float)size, t.muted);
                const float x = (float)(r.right - px(18)), y = r.bottom / 2.f - px(2);
                Pen pen(color(t.muted), (float)px(1));
                pen.SetLineJoin(LineJoinRound);
                PointF pts[]{{x, y}, {x + px(4), y + px(4)}, {x + px(8), y}};
                g.DrawLines(&pen, pts, 3);
                textBox.left = px(32);
                textBox.right -= px(27);
                alignment = DT_LEFT;
            } else if (id == IDC_UPDATE) {
                const int size = px(13);
                glyph(g, IDC_UPDATE, (float)px(10), (r.bottom - size) / 2.f, (float)size, tint);
                textBox.left += px(18);
            }
        }
    }
    if (!switchOnly) label(dc, textBox, text, font, tint, alignment);
    if (GetFocus() == w && !(SendMessageW(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        RECT f = r;
        InflateRect(&f, -px(4), -px(4));
        DrawFocusRect(dc, &f);
    }
}
void Panel::timer() {
    const bool needed = !settings && active && IsWindowVisible(dialog) && !IsIconic(dialog);
    if (needed && !rateTimer) {
        rateTimer = SetTimer(dialog, 1, 1000, nullptr) != 0;
    } else if (!needed && rateTimer) {
        KillTimer(dialog, 1);
        rateTimer = false;
    }
}
void Panel::refreshRate() {
    wchar_t text[35]{};
    swprintf_s(text, L"%.1f Hz", active ? rate.load() / 10.0 : 0.0);
    caption(dialog, IDC_RATE, text);
}
void Panel::selectPage(bool next) {
    settings = next;
    for (int id = IDC_STATE; id <= IDC_MONITOR_TEXT; ++id) {
        showOnPage(dialog, id, !settings && (id != IDC_SAVER || availableSaver));
    }
    for (int id : formIds) {
        showOnPage(dialog, id, settings);
    }
    caption(dialog, IDC_HEADING, settings ? L"工具设置" : L"会话概览");
    refresh();
    RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
void Panel::refresh() {
    if (!dialog) {
        return;
    }
    const auto v = read();
    active = v.active;
    availableSaver = v.policy == Traffic::OtherRelay || v.policy == Traffic::LimitedRelay;
    group = v.host.sessionGroup;
    timer();
    if (settings) {
        refreshSettings(v);
        return;
    }
    const auto t = theme(dark, highContrast);
    auto dot = v.renderError            ? (highContrast ? t.ink : RGB(242, 134, 122))
               : active                 ? t.live
               : v.mode == Mode::Paused || v.sessionPaused ? t.subCard
                                        : t.idle;
    if (statusDot != dot) {
        statusDot = dot;
        auto area = units(dialog, 71, 55, 81, 64);
        InvalidateRect(dialog, &area, FALSE);
    }
    auto state = v.renderError            ? L"绘制出错"
                 : v.sessionPaused        ? L"本次连接已暂停"
                 : v.mode == Mode::Paused ? L"已暂停补帧"
                 : !v.hasDisplay          ? L"等待显示器"
                 : active                 ? L"正在补帧"
                 : v.host.desktops < 0    ? L"等待 AirHand"
                                          : L"等待远控连接";
    caption(dialog, IDC_STATE, state);
    std::wstring detail = v.status;
    if (v.host.desktops > 0) {
        if (v.host.desktops > 1) {
            detail += L"  ·  直连 " + std::to_wstring(v.host.direct) + L" / 中转 " +
                      std::to_wstring(v.host.relay) + L" / 未知 " +
                      std::to_wstring(v.host.desktops - v.host.direct - v.host.relay);
        } else if (v.mode == Mode::Paused) {
            detail += v.host.direct ? L"  ·  桌面直连" : v.host.relay ? L"  ·  中转" : L"  ·  媒体路径未知";
        }
        detail += v.host.server == Server::UpstreamDefault ? L"  ·  默认服务"
                  : v.host.server == Server::Other         ? L"  ·  其他服务"
                                                           : L"";
        if (!v.host.observing) {
            detail += L"  ·  路径事件暂不可用";
        }
    } else if (v.mode == Mode::Auto && !v.sessionPaused && v.hasDisplay && !v.renderError) {
        detail = v.host.desktops < 0 ? L"正在等待被控端报告会话状态" : L"有桌面会话接入时自动开始补帧";
    }
    caption(dialog, IDC_ROUTE, detail);
    int marker = active ? v.effectiveSize : v.size;
    caption(dialog, IDC_TARGET_LABEL,
            std::wstring(active ? L"生效帧率" : L"目标帧率") + L"  ·  " + std::to_wstring(marker) + L"×" +
                std::to_wstring(marker));
    caption(dialog, IDC_TARGET, std::to_wstring(active ? v.effectiveFps : v.fps) + L" FPS");
    refreshRate();
    auto monitor = selectDisplay(v.screens, v.device);
    caption(dialog, IDC_MONITOR_TEXT, monitor ? screenLabel(*monitor) : L"所选显示器已离线");
    caption(dialog, IDC_MEASURE, v.measuring ? L"测量中…" : L"测量像素");
    EnableWindow(GetDlgItem(dialog, IDC_MEASURE), active && !v.measuring);
    caption(dialog, IDC_RESULT,
            !v.measured.empty() ? v.measured
            : v.measuring       ? L"正在采样，约 6 秒"
            : active            ? L"像素变化测量耗时 6 秒"
                                : L"补帧开始后可测量像素变化");
    ShowWindow(GetDlgItem(dialog, IDC_SAVER), availableSaver ? SW_SHOWNA : SW_HIDE);
    checked(dialog, IDC_SAVER, v.policy == Traffic::LimitedRelay);
}
void Panel::refreshSettings(const PanelView& v) {
    for (int i = 0; i < 3; ++i) {
        checked(dialog, IDC_MODE_AUTO + i, i == static_cast<int>(v.mode));
    }
    for (int i = 0; i < 4; ++i) {
        checked(dialog, IDC_FPS_15 + i, markerRates[i] == v.fps);
        checked(dialog, IDC_SIZE_ONE + i, markerSizes[i] == v.size);
    }
    displayOptions = displayChoices(v.screens, v.device);
    selectedDisplay = v.device;
    auto selection = std::find_if(displayOptions.begin(), displayOptions.end(),
                                  [&](const DisplayChoice& opt) { return opt.name == v.device; });
    caption(dialog, IDC_DISPLAY, selection->label);
    EnableWindow(GetDlgItem(dialog, IDC_IDENTIFY), v.hasDisplay);
    caption(dialog, IDC_STARTUP_LABEL, v.installed ? L"登录 Windows 时启动" : L"登录 Windows 时启动（安装版可用）");
    EnableWindow(GetDlgItem(dialog, IDC_STARTUP), v.installed);
    checked(dialog, IDC_STARTUP, v.startup);
    checked(dialog, IDC_PRIVACY_INPUT, v.guardLocalInput);
    checked(dialog, IDC_PRIVACY_CURSOR, v.hideCursor);
    EnableWindow(GetDlgItem(dialog, IDC_PRIVACY_INPUT), v.privacyState == PrivacyState::Off);
    const bool missing = v.customImage && !v.thumbnail;
    if (thumbnail != v.thumbnail || missingThumbnail != missing) {
        thumbnail = v.thumbnail;
        missingThumbnail = missing;
        InvalidateRect(GetDlgItem(dialog, IDC_PRIVACY_THUMB), nullptr, FALSE);
    }
    auto prefix = v.privacyState == PrivacyState::Session ? L"已开启 · " :
                  v.privacyState == PrivacyState::Preview ? L"试显中 · " : L"";
    caption(dialog, IDC_PRIVACY_NAME, prefix + v.privacyName);
    EnableWindow(GetDlgItem(dialog, IDC_PRIVACY_RESET), v.customImage);
    caption(dialog, IDC_PRIVACY_PREVIEW, v.privacyState == PrivacyState::Off ? L"试显 5 秒" : L"关闭屏保");
    EnableWindow(GetDlgItem(dialog, IDC_UPDATE), !v.updating);
    caption(dialog, IDC_UPDATE, v.updating ? L"正在检查…" : L"检查更新");
    caption(dialog, IDC_FEEDBACK, v.notice);
}
void Panel::chooseDisplay() {
    const auto offered = displayOptions;
    auto menu = CreatePopupMenu();
    if (!menu) {
        return;
    }
    for (size_t i = 0; i < offered.size(); ++i) {
        menuChoice(menu, 1 + static_cast<UINT>(i), offered[i].label, offered[i].name == selectedDisplay);
    }
    RECT rc{};
    GetWindowRect(GetDlgItem(dialog, IDC_DISPLAY), &rc);
    const auto picked =
        TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, rc.left, rc.bottom, dialog, nullptr);
    DestroyMenu(menu);
    if (picked > 0 && static_cast<size_t>(picked) <= offered.size()) {
        change({IDC_DISPLAY, 0, offered[picked - 1].name});
    }
}
INT_PTR Panel::handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG: {
        auto windowTitle = L"AirHand Frame Keeper v" + std::wstring(updates::version);
        SetWindowTextW(dialog, windowTitle.c_str());
        caption(dialog, IDC_VERSION, L"v" + std::wstring(updates::version));
        auto icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        SendMessageW(dialog, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(dialog, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        for (auto w = GetWindow(dialog, GW_CHILD); w; w = GetWindow(w, GW_HWNDNEXT)) {
            wchar_t cls[32]{};
            GetClassNameW(w, cls, ARRAYSIZE(cls));
            if (!lstrcmpiW(cls, L"Button")) {
                SetWindowSubclass(w, buttonProc, 1, reinterpret_cast<DWORD_PTR>(this));
            } else if (!lstrcmpiW(cls, L"Static")) {
                SetWindowSubclass(w, textProc, 1, 0);
            }
        }
        palette(true);
        fonts();
        selectPage(settings);
        SetFocus(GetDlgItem(dialog, settings ? IDC_SETTINGS : IDC_OVERVIEW));
        return FALSE;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        if (id == IDCANCEL) {
            DestroyWindow(dialog);
            return TRUE;
        }
        if (HIWORD(wp) != BN_CLICKED) {
            break;
        }
        if (id == IDC_OVERVIEW || id == IDC_SETTINGS) {
            if (settings != (id == IDC_SETTINGS)) {
                selectPage(id == IDC_SETTINGS);
            }
        } else if (id == IDC_DISPLAY) {
            chooseDisplay();
        } else if (id >= IDC_MODE_AUTO && id <= IDC_MODE_PAUSED) {
            change({IDC_MODE, id - IDC_MODE_AUTO});
        } else if (id >= IDC_FPS_15 && id <= IDC_FPS_120) {
            change({IDC_FPS, markerRates[id - IDC_FPS_15]});
        } else if (id >= IDC_SIZE_ONE && id <= IDC_SIZE_SIXTEEN) {
            change({IDC_PIXEL_SIZE, markerSizes[id - IDC_SIZE_ONE]});
        } else if (id == IDC_MEASURE || id == IDC_UPDATE || id == IDC_IDENTIFY || id == IDC_DIAGNOSTICS ||
                   id == IDC_PRIVACY_PICK || id == IDC_PRIVACY_RESET || id == IDC_PRIVACY_PREVIEW) {
            change({id});
        } else if (id == IDC_STARTUP || id == IDC_SAVER || id == IDC_PRIVACY_INPUT || id == IDC_PRIVACY_CURSOR) {
            change({id, IsDlgButtonChecked(dialog, id) == BST_CHECKED, {}, group});
        } else {
            break;
        }
        return TRUE;
    }
    case WM_DRAWITEM:
        if (wp == IDC_PRIVACY_THUMB && lp) {
            const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            drawPrivacyImage(item.hDC, item.rcItem, thumbnail.get(), true, missingThumbnail);
            return TRUE;
        }
        break;
    case WM_NOTIFY: {
        auto hdr = reinterpret_cast<NMHDR*>(lp);
        DWORD_PTR buttonData{};
        if (hdr && hdr->code == NM_CUSTOMDRAW && GetWindowSubclass(hdr->hwndFrom, buttonProc, 1, &buttonData)) {
            const auto stage = reinterpret_cast<NMCUSTOMDRAW*>(lp)->dwDrawStage;
            if (stage == CDDS_PREERASE || stage == CDDS_PREPAINT) {
                // A native button may also try painting during state changes, outside WM_PAINT.
                SetWindowLongPtrW(dialog, DWLP_MSGRESULT, CDRF_SKIPDEFAULT);
                return TRUE;
            }
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT p{};
        auto dc = BeginPaint(dialog, &p);
        paint(dc);
        EndPaint(dialog, &p);
        return TRUE;
    }
    case WM_ERASEBKGND:
        // WM_PAINT covers the client area after the children have been arranged.
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, 1);
        return TRUE;
    case WM_PRINTCLIENT:
        paint(reinterpret_cast<HDC>(wp));
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        const auto t = theme(dark, highContrast);
        const bool card = id >= IDC_STATE && id <= IDC_RATE;
        const bool strong = id == IDC_STATE || id == IDC_TARGET || id == IDC_RATE;
        const bool secondary = id == IDC_VERSION || id == IDC_RESULT || id == IDC_FEEDBACK || id == IDC_PRIVACY_NAME;
        const auto bg = card ? t.card : t.page, fg = card        ? (strong ? t.onCard : t.subCard)
                                                     : secondary ? t.muted
                                                                 : t.ink;
        auto dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, fg);
        SetBkColor(dc, bg);
        SetDCBrushColor(dc, bg);
        return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
    }
    case WM_TIMER:
        if (wp == 1 && rateTimer) {
            refreshRate();
            return TRUE;
        }
        break;
    case WM_SHOWWINDOW:
    case WM_SIZE:
        timer();
        break;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            refresh();
        }
        break;
    case WM_DPICHANGED:
        PostMessageW(dialog, rebuildFonts, 0, 0);
        break;
    case rebuildFonts:
        fonts();
        return TRUE;
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED:
        if (palette(msg != WM_SETTINGCHANGE)) {
            refresh();
            RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
        break;
    case WM_CLOSE:
        DestroyWindow(dialog);
        return TRUE;
    case WM_NCDESTROY:
        KillTimer(dialog, 1);
        rateTimer = false;
        clearFonts();
        thumbnail.reset();
        missingThumbnail = false;
        displayOptions.clear();
        hot = nullptr;
        dialog = nullptr;
        if (graphicsToken) {
            GdiplusShutdown(graphicsToken);
            graphicsToken = 0;
        }
        break;
    }
    return FALSE;
}
