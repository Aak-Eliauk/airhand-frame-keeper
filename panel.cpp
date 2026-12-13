#include "panel.h"
#include "update.h"
#include <dwmapi.h>
#include <gdiplus.h>
#include <cmath>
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
    COLORREF page, rail, ink, muted, edge, track, selected, onSelected, card, onCard, subCard, nav,
        accent, live, idle, faint, knob;
};
Theme theme(bool dark, bool contrast) {
    if (contrast) {
        auto bg = GetSysColor(COLOR_WINDOW), fg = GetSysColor(COLOR_WINDOWTEXT);
        auto hi = GetSysColor(COLOR_HIGHLIGHT), on = GetSysColor(COLOR_HIGHLIGHTTEXT);
        return {bg, bg, fg, fg, fg, bg, hi, on, bg, fg, fg, bg, fg, hi, fg, bg, fg};
    }
    if (dark) {
        return {RGB(28,30,33), RGB(22,24,26), RGB(242,244,245), RGB(174,181,188),
                RGB(58,63,67), RGB(43,47,51), RGB(114,224,192), RGB(11,41,34),
                RGB(26,51,47), RGB(229,250,242), RGB(166,205,193), RGB(36,61,56),
                RGB(115,227,193), RGB(95,226,180), RGB(243,184,102), RGB(40,44,47), RGB(62,69,75)};
    }
    return {RGB(255,255,255), RGB(246,248,249), RGB(26,32,38), RGB(94,105,116),
            RGB(225,230,233), RGB(240,243,245), RGB(11,113,94), RGB(255,255,255),
            RGB(232,248,242), RGB(20,61,52), RGB(59,105,93), RGB(222,242,235),
            RGB(5,108,89), RGB(12,157,113), RGB(193,119,25), RGB(245,247,248), RGB(183,192,199)};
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
    } else if (kind == IDC_PRIVACY_PAGE) {
        GraphicsPath shield;
        shield.AddLine(10.f, 1.8f, 17.f, 4.6f);
        shield.AddBezier(17.f, 4.6f, 17.2f, 11.8f, 16.f, 15.3f, 10.f, 18.2f);
        shield.AddBezier(10.f, 18.2f, 4.f, 15.3f, 2.8f, 11.8f, 3.f, 4.6f);
        shield.CloseFigure();
        g.DrawPath(&pen, &shield);
        g.DrawLine(&pen, 7.f, 9.8f, 9.f, 11.8f);
        g.DrawLine(&pen, 9.f, 11.8f, 13.f, 7.8f);
    } else if (kind == IDC_DIAGNOSTICS) {
        g.DrawRectangle(&pen, 6.5f, 6.5f, 10.5f, 11.f);
        PointF pts[]{{12.5f, 4.f}, {12.5f, 2.5f}, {2.5f, 2.5f}, {2.5f, 13.f}, {4.f, 13.f}};
        g.DrawLines(&pen, pts, 5);
    } else if (kind == IDC_PAUSE) {
        SolidBrush brush(color(tint));
        g.FillRectangle(&brush, 4.f, 3.5f, 4.f, 13.f);
        g.FillRectangle(&brush, 12.f, 3.5f, 4.f, 13.f);
    } else if (kind == IDC_MODE_AUTO) {
        PointF tri[]{{5.f, 2.f}, {17.f, 10.f}, {5.f, 18.f}};
        SolidBrush brush(color(tint));
        g.FillPolygon(&brush, tri, 3);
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
// A static field of pixels evokes the marker without producing extra desktop updates.
void pixelWave(Graphics& g, const RECT& bounds, COLORREF tint) {
    const auto saved = g.Save();
    g.TranslateTransform(static_cast<float>(bounds.left), static_cast<float>(bounds.top));
    g.ScaleTransform((bounds.right - bounds.left) / 200.f, (bounds.bottom - bounds.top) / 86.f);
    SolidBrush brush(color(tint));
    for (int x = 0; x < 35; ++x) {
        const float u = x / 34.f;
        const float line = 42 + 15 * std::sin(7.4f * u - .4f) - 7 * std::sin(12.f * u);
        for (int row = 0; row < 14; ++row) {
            const float y = 4.f + row * 6;
            const float distance = std::abs(y - line);
            const float weight = (std::max)(0.f, 1 - distance / 31.f) * std::sin(u * 3.14159f);
            const float side = 1.6f + 2.9f * weight;
            const auto alpha = static_cast<BYTE>(17 + weight * 194);
            brush.SetColor(Color(alpha, GetRValue(tint), GetGValue(tint), GetBValue(tint)));
            g.FillEllipse(&brush, 2.f + x * 5.75f - side / 2, y - side / 2, side, side);
        }
    }
    g.Restore(saved);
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
constexpr int overviewIds[]{IDC_STATE, IDC_ROUTE, IDC_TARGET_LABEL, IDC_TARGET, IDC_RATE_LABEL, IDC_RATE,
    IDC_SIZE_LABEL, IDC_SIZE_VALUE, IDC_MONITOR_TEXT, IDC_MEASURE, IDC_RESULT, IDC_PAUSE,
    IDC_SHIELD_TITLE, IDC_SHIELD_STATUS, IDC_QUICK_PRIVACY};
constexpr int formIds[]{IDC_MODE_LABEL, IDC_MODE_AUTO, IDC_MODE_MANUAL, IDC_MODE_PAUSED, IDC_MODE_HINT,
    IDC_DISPLAY_LABEL, IDC_DISPLAY, IDC_FPS_LABEL, IDC_FPS_15, IDC_FPS_30, IDC_FPS_60, IDC_FPS_120,
    IDC_PIXEL_SIZE_LABEL, IDC_SIZE_ONE, IDC_SIZE_FOUR, IDC_SIZE_EIGHT, IDC_SIZE_SIXTEEN, IDC_STARTUP_LABEL,
    IDC_STARTUP, IDC_STARTUP_HINT, IDC_IDENTIFY, IDC_DIAGNOSTICS};
constexpr int privacyIds[]{IDC_PRIVACY_THUMB, IDC_PRIVACY_LABEL, IDC_PRIVACY_NAME, IDC_PRIVACY_PICK,
    IDC_PRIVACY_RESET, IDC_PRIVACY_PREVIEW, IDC_PRIVACY_INPUT_LABEL, IDC_PRIVACY_INPUT,
    IDC_PRIVACY_CURSOR_LABEL, IDC_PRIVACY_CURSOR, IDC_PRIVACY_ACTION, IDC_INPUT_HINT, IDC_CURSOR_HINT};
bool navigation(int id) {
    return id == IDC_OVERVIEW || id == IDC_SETTINGS || id == IDC_PRIVACY_PAGE;
}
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
    for (auto f : {headingFont, mediumFont, metricFont, smallFont, brandFont, statusFont}) {
        if (f) DeleteObject(f);
    }
    headingFont = mediumFont = metricFont = smallFont = brandFont = statusFont = nullptr;
}
void Panel::fonts() {
    auto base = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
    LOGFONTW face{};
    if (!GetObjectW(base, sizeof face, &face)) return;
    HFONT old[]{headingFont, mediumFont, metricFont, smallFont, brandFont, statusFont};
    auto make = [&](int pts, int weight, const wchar_t* family) {
        face.lfHeight = -MulDiv(pts, GetDpiForWindow(dialog), 72);
        face.lfWeight = weight;
        face.lfQuality = CLEARTYPE_QUALITY;
        wcscpy_s(face.lfFaceName, family);
        return CreateFontIndirectW(&face);
    };
    headingFont = make(16, FW_SEMIBOLD, L"Microsoft YaHei UI");
    mediumFont = make(10, FW_SEMIBOLD, L"Microsoft YaHei UI");
    statusFont = make(13, FW_SEMIBOLD, L"Microsoft YaHei UI");
    metricFont = make(20, FW_SEMIBOLD, L"Segoe UI");
    brandFont = make(10, FW_BOLD, L"Segoe UI");
    smallFont = make(9, FW_NORMAL, L"Microsoft YaHei UI");
    auto set = [&](int id, HFONT font) {
        SendDlgItemMessageW(dialog, id, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : base), TRUE);
    };
    set(IDC_HEADING, headingFont);
    set(IDC_STATE, statusFont);
    set(IDC_BRAND, brandFont);
    for (int id : {IDC_MONITOR_TEXT, IDC_SHIELD_TITLE, IDC_PRIVACY_LABEL, IDC_PRIVACY_INPUT_LABEL,
                   IDC_PRIVACY_CURSOR_LABEL, IDC_STARTUP_LABEL}) set(id, mediumFont);
    for (int id : {IDC_VERSION, IDC_RATE_LABEL, IDC_TARGET_LABEL, IDC_SIZE_LABEL, IDC_ROUTE, IDC_RESULT,
                   IDC_SHIELD_STATUS, IDC_FEEDBACK, IDC_STARTUP_HINT, IDC_INPUT_HINT, IDC_CURSOR_HINT,
                   IDC_MODE_HINT, IDC_PRIVACY_NAME}) set(id, smallFont);
    for (auto f : old) if (f) DeleteObject(f);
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
    if (GetClipBox(dc, &clip) == NULLREGION) return;
    const auto t = theme(dark, highContrast);
    RECT client{};
    GetClientRect(dialog, &client);
    fill(dc, client, t.page);
    auto rail = units(dialog, 0, 0, 86, 239);
    rail.bottom = client.bottom;
    fill(dc, rail, t.rail);
    fill(dc, {rail.right - 1, 0, rail.right, client.bottom}, t.edge);
    const float scale = GetDpiForWindow(dialog) / 96.f;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    auto divider = [&](int x1, int y1, int x2, int y2) {
        const auto line = units(dialog, x1, y1, x2, y2);
        Pen pen(color(t.edge));
        g.DrawLine(&pen, Point(line.left, line.top), Point(line.right, line.bottom));
    };
    auto icon = [&](int kind, RECT area, float size, COLORREF ink) {
        size *= scale;
        glyph(g, kind, (area.left + area.right - size) / 2, (area.top + area.bottom - size) / 2, size, ink);
    };
    auto brand = units(dialog, 10, 16, 27, 33);
    brand.bottom = brand.top + brand.right - brand.left;
    roundBox(g, brand, 8 * scale, t.selected, t.selected);
    icon(IDC_DISPLAY, brand, 19, t.onSelected);
    divider(11, 198, 75, 198);
    if (page == Page::Settings) {
        divider(102, 184, 385, 184);
        return;
    }
    if (page == Page::Privacy) {
        divider(102, 113, 385, 113);
        divider(102, 161, 385, 161);
        return;
    }
    const auto card = units(dialog, 102, 42, 385, 144);
    const auto base = units(dialog, 102, 94, 385, 144);
    roundBox(g, card, 13 * scale, t.page, t.edge);
    const auto header = g.Save();
    g.SetClip(Rect(card.left, card.top, card.right - card.left, base.top - card.top), CombineModeIntersect);
    roundBox(g, card, 13 * scale, t.card, t.edge);
    g.Restore(header);
    const auto wave = units(dialog, 276, 46, 379, 89);
    RECT visible{};
    if (!availableSaver && !highContrast && IntersectRect(&visible, &wave, &clip)) pixelWave(g, wave, t.accent);
    const auto dot = units(dialog, 114, 55, 123, 65);
    const float size = (dot.right - dot.left) * .56f;
    const float x = (dot.right + dot.left) / 2.f, y = (dot.top + dot.bottom) / 2.f;
    SolidBrush halo(Color(38, GetRValue(statusDot), GetGValue(statusDot), GetBValue(statusDot)));
    SolidBrush signal(color(statusDot));
    g.FillEllipse(&halo, x - size, y - size, size * 2, size * 2);
    g.FillEllipse(&signal, x - size / 2, y - size / 2, size, size);
    divider(195, 103, 195, 135);
    divider(288, 103, 288, 135);
    divider(102, 190, 385, 190);
    auto displayIcon = units(dialog, 102, 158, 123, 179);
    auto shieldIcon = units(dialog, 102, 202, 123, 223);
    roundBox(g, displayIcon, 9 * scale, t.faint, t.faint);
    roundBox(g, shieldIcon, 9 * scale, shieldOn ? t.nav : t.faint, shieldOn ? t.nav : t.faint);
    icon(IDC_DISPLAY, displayIcon, 20, t.muted);
    icon(IDC_PRIVACY_PAGE, shieldIcon, 20, shieldOn ? t.accent : t.muted);
}
void Panel::paintMetric(const DRAWITEMSTRUCT& item) {
    const auto t = theme(dark, highContrast);
    auto dc = item.hDC;
    auto box = item.rcItem;
    fill(dc, box, t.page);
    wchar_t text[48]{};
    GetWindowTextW(item.hwndItem, text, ARRAYSIZE(text));
    auto unit = wcsrchr(text, L' ');
    if (unit) *unit++ = 0;
    const auto old = SelectObject(dc, metricFont);
    TEXTMETRICW numberMetrics{}, unitMetrics{};
    SIZE width{};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &width);
    GetTextMetricsW(dc, &numberMetrics);
    SelectObject(dc, smallFont);
    GetTextMetricsW(dc, &unitMetrics);
    const auto baseline = box.top + (box.bottom - box.top - numberMetrics.tmHeight) / 2 + numberMetrics.tmAscent;
    label(dc, box, text, metricFont, t.ink);
    if (unit) {
        box.left += width.cx + MulDiv(6, GetDpiForWindow(dialog), 96);
        box.top = baseline - unitMetrics.tmAscent;
        box.bottom = box.top + unitMetrics.tmHeight;
        label(dc, box, unit, smallFont, t.muted);
    }
    SelectObject(dc, old);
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
    const bool nav = navigation(id);
    const bool side = nav || id == IDC_UPDATE;
    const bool toggle = id == IDC_STARTUP || id == IDC_PRIVACY_INPUT || id == IDC_PRIVACY_CURSOR || id == IDC_SAVER;
    const bool enabled = IsWindowEnabled(w) != FALSE;
    const bool checkedNow = SendMessageW(w, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool hover = hot == w && enabled;
    const bool pressed = (SendMessageW(w, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
    const int dpi = GetDpiForWindow(w);
    auto px = [dpi](int n) { return MulDiv(n, dpi, 96); };
    auto t = theme(dark, highContrast);
    auto font = reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0));
    RECT textBox = r;
    COLORREF tint = enabled ? t.ink : t.muted;
    UINT alignment = DT_CENTER;
    fill(dc, r, side ? t.rail : id == IDC_SAVER ? t.card : t.page);
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        if (side) {
            const bool selected = (id == IDC_SETTINGS && page == Page::Settings) ||
                                  (id == IDC_OVERVIEW && page == Page::Overview) ||
                                  (id == IDC_PRIVACY_PAGE && page == Page::Privacy);
            if (hover || selected || pressed) {
                const auto bg = selected ? t.nav : t.track;
                roundBox(g, r, (float)px(8), bg, highContrast ? t.ink : bg);
            }
            const int size = px(17);
            tint = selected ? t.accent : nav && enabled ? t.ink : t.muted;
            glyph(g, id, (float)px(12), (r.bottom - size) / 2.f, (float)size, selected ? tint : t.muted);
            textBox.left += px(39);
            alignment = DT_LEFT;
            if (selected) font = mediumFont;
        } else if (segment(id)) {
            const bool first = id == IDC_MODE_AUTO || id == IDC_FPS_15 || id == IDC_SIZE_ONE;
            const bool last = id == IDC_MODE_PAUSED || id == IDC_FPS_120 || id == IDC_SIZE_SIXTEEN;
            RECT track = r;
            if (!first) track.left -= px(10);
            if (!last) track.right += px(10);
            roundBox(g, track, (float)px(9), t.track, highContrast ? t.edge : t.track);
            RECT pill = r;
            InflateRect(&pill, -px(3), -px(3));
            if (checkedNow || hover || pressed) {
                const auto bg = highContrast && checkedNow ? t.selected : checkedNow ? t.page : t.faint;
                roundBox(g, pill, (float)px(6), bg, checkedNow ? t.edge : bg);
            }
            if (checkedNow) tint = highContrast ? t.onSelected : t.accent;
        } else if (toggle) {
            const int height = r.bottom;
            const auto bg = !enabled && !highContrast ? t.edge : checkedNow ? t.selected : t.knob;
            roundBox(g, r, height / 2.f, bg, highContrast ? t.ink : bg);
            const int d = height - 2 * px(3), x = checkedNow ? r.right - px(3) - d : px(3);
            const auto handle = !enabled && checkedNow ? t.muted : checkedNow ? t.onSelected :
                                highContrast ? t.page : RGB(255,255,255);
            SolidBrush knob(color(handle));
            g.FillEllipse(&knob, x, px(3), d, d);
        } else {
            const bool solid = enabled && (id == IDC_PAUSE || id == IDC_PRIVACY_ACTION);
            auto face = solid ? t.selected : pressed ? t.track : hover || !enabled ? t.faint : t.page;
            if (solid && (hover || pressed) && !highContrast) face = dark ? RGB(145,237,210) : RGB(6,92,76);
            roundBox(g, r, (float)px(8), face, solid ? face : hover ? t.muted : t.edge);
            tint = solid ? t.onSelected : tint;
            if (id == IDC_DISPLAY) {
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
            } else if (id == IDC_PAUSE || id == IDC_DIAGNOSTICS || id == IDC_PRIVACY_ACTION) {
                const int size = px(15), gap = px(6);
                const int kind = id == IDC_PAUSE && paused ? IDC_MODE_AUTO :
                                 id == IDC_PRIVACY_ACTION ? IDC_PRIVACY_PAGE : id;
                auto saved = SelectObject(dc, font);
                SIZE extent{};
                GetTextExtentPoint32W(dc, text, lstrlenW(text), &extent);
                SelectObject(dc, saved);
                const int x = (r.right - extent.cx - gap - size) / 2;
                if (x >= px(4)) {
                    glyph(g, kind, (float)x, (r.bottom - size) / 2.f, (float)size, tint);
                    textBox.left = size + gap;
                }
            }
        }
    }
    if (!toggle) label(dc, textBox, text, font, tint, alignment);
    if (GetFocus() == w && !(SendMessageW(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        RECT f = r;
        InflateRect(&f, -px(2), -px(2));
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Pen outline(color(toggle || id == IDC_PAUSE || id == IDC_PRIVACY_ACTION ? t.onSelected : t.accent),
                    (float)px(1));
        if (toggle) {
            const int diameter = f.bottom - f.top;
            g.DrawEllipse(&outline, Rect(checkedNow ? f.right - diameter : f.left, f.top, diameter, diameter));
        } else {
            g.DrawRectangle(&outline, Rect(f.left, f.top, f.right - f.left - 1, f.bottom - f.top - 1));
        }
    }
}
void Panel::timer() {
    const bool needed = page == Page::Overview && active && IsWindowVisible(dialog) && !IsIconic(dialog);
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
void Panel::selectPage(Page next) {
    page = next;
    for (int id : overviewIds) showOnPage(dialog, id, page == Page::Overview);
    for (int id : formIds) showOnPage(dialog, id, page == Page::Settings);
    for (int id : privacyIds) showOnPage(dialog, id, page == Page::Privacy);
    showOnPage(dialog, IDC_FEEDBACK, page != Page::Overview);
    caption(dialog, IDC_HEADING, page == Page::Overview ? L"会话概览" :
                                 page == Page::Settings ? L"补帧设置" : L"隐私屏保");
    refresh();
    RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
void Panel::refresh() {
    if (!dialog) return;
    const auto v = read();
    active = v.active;
    group = v.host.sessionGroup;
    desktopPeriod = v.host.desktops > 0 ? v.host.desktopPeriod : 0;
    caption(dialog, IDC_UPDATE, v.updating ? L"正在检查…" : L"检查更新");
    EnableWindow(GetDlgItem(dialog, IDC_UPDATE), !v.updating);
    timer();
    const bool showSaver = page == Page::Overview &&
                           (v.policy == Traffic::OtherRelay || v.policy == Traffic::LimitedRelay);
    showOnPage(dialog, IDC_SAVER, showSaver);
    showOnPage(dialog, IDC_SAVER_LABEL, showSaver);
    const bool hasShield = v.privacyState != PrivacyState::Off;
    if (availableSaver != showSaver || shieldOn != hasShield) {
        availableSaver = showSaver;
        shieldOn = hasShield;
        InvalidateRect(dialog, nullptr, FALSE);
    }
    if (page != Page::Overview) {
        if (page == Page::Settings) refreshSettings(v);
        else refreshPrivacy(v);
        return;
    }
    const auto t = theme(dark, highContrast);
    paused = v.mode == Mode::Paused || v.sessionPaused;
    caption(dialog, IDC_PAUSE, paused ? L"恢复补帧" : L"暂停补帧");
    const auto dot = v.renderError ? (highContrast ? t.ink : RGB(214,82,74)) :
                     active ? t.live : paused ? t.idle : t.subCard;
    if (statusDot != dot) {
        statusDot = dot;
        auto area = units(dialog, 111, 53, 125, 67);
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
    if (v.host.desktops > 0 && !v.host.observing && !v.renderError && v.hasDisplay) {
        detail = L"媒体路径未知  ·  暂时无法接收路径事件";
    } else if (v.host.desktops > 1 && !v.renderError && v.hasDisplay) {
        detail = L"直连 " + std::to_wstring(v.host.direct) + L"  ·  中转 " + std::to_wstring(v.host.relay) +
                 L"  ·  未知 " + std::to_wstring(v.host.desktops - v.host.direct - v.host.relay);
        if (v.policy == Traffic::PublicRelay) detail += L"  ·  公共中转上限 15 FPS";
    } else if (v.host.desktops > 0 && v.hasDisplay && !v.renderError) {
        if (paused) detail = v.host.direct ? L"桌面直连" : v.host.relay ? L"中转连接" : L"媒体路径未知";
        else if (v.host.direct && !v.host.relay) detail = L"桌面直连";
        if (paused || (v.host.direct && !v.host.relay))
            detail += v.mode == Mode::Auto ? L"  ·  自动启停" : v.mode == Mode::Manual ? L"  ·  持续补帧" : L"";
    } else if (v.mode == Mode::Auto && !v.sessionPaused && v.hasDisplay && !v.renderError) {
        detail = v.host.desktops < 0 ? L"正在等待被控端报告会话状态" : L"有桌面会话接入时自动开始补帧";
    }
    caption(dialog, IDC_ROUTE, detail);
    const int marker = active ? v.effectiveSize : v.size;
    caption(dialog, IDC_TARGET_LABEL, active ? L"生效帧率" : L"目标帧率");
    caption(dialog, IDC_TARGET, std::to_wstring(active ? v.effectiveFps : v.fps) + L" FPS");
    caption(dialog, IDC_SIZE_VALUE, std::to_wstring(marker) + L"×" + std::to_wstring(marker) + L" px");
    refreshRate();
    auto monitor = selectDisplay(v.screens, v.device);
    caption(dialog, IDC_MONITOR_TEXT, monitor ? screenLabel(*monitor) : L"所选显示器已离线");
    caption(dialog, IDC_MEASURE, v.measuring ? L"测量中…" : L"测量像素");
    EnableWindow(GetDlgItem(dialog, IDC_MEASURE), active && !v.measuring);
    caption(dialog, IDC_RESULT, !v.measured.empty() ? v.measured :
            v.measuring ? L"正在采样，约 6 秒" : active ? L"测量屏幕角落的实际刷新频率，耗时 6 秒" :
            !v.hasDisplay ? L"请在补帧设置中选择在线的显示器" : L"补帧开始后可测量像素变化");
    if (showSaver) checked(dialog, IDC_SAVER, v.policy == Traffic::LimitedRelay);
    const auto status = v.privacyState == PrivacyState::Preview ? L"试显中  ·  本机 Ctrl+Esc 退出" :
                        shieldOn ? L"已开启  ·  本机 Ctrl+Esc 退出" :
                        !desktopPeriod ? L"连接后可开启，断开后自动恢复" :
                        v.customImage ? L"已关闭  ·  自定义图片" : L"已关闭  ·  默认纯黑";
    caption(dialog, IDC_SHIELD_STATUS, status);
    caption(dialog, IDC_QUICK_PRIVACY, shieldOn ? L"关闭屏保" : desktopPeriod ? L"开启屏保" : L"屏保设置");
}
void Panel::refreshSettings(const PanelView& v) {
    caption(dialog, IDC_FEEDBACK, v.notice);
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
    caption(dialog, IDC_MODE_HINT, v.sessionPaused ? L"本次连接已暂停，可在概览恢复补帧。" :
            v.mode == Mode::Auto ? L"远控接入时开始补帧，断开后自动待命。" :
            v.mode == Mode::Manual ? L"没有远控连接时也会补帧，适合本机测试。" : L"暂停期间不会更新屏幕角落的像素。");
    caption(dialog, IDC_STARTUP_HINT, v.installed ? L"启动后在系统托盘待命。" : L"使用安装版即可设置登录自启。");
    EnableWindow(GetDlgItem(dialog, IDC_STARTUP), v.installed);
    checked(dialog, IDC_STARTUP, v.startup);
}
void Panel::refreshPrivacy(const PanelView& v) {
    checked(dialog, IDC_PRIVACY_INPUT, v.guardLocalInput);
    checked(dialog, IDC_PRIVACY_CURSOR, v.hideCursor);
    EnableWindow(GetDlgItem(dialog, IDC_PRIVACY_INPUT), !shieldOn);
    caption(dialog, IDC_INPUT_HINT, shieldOn ? L"关闭屏保后可更改此项。本机按 Ctrl+Esc 退出屏保。" :
            v.guardLocalInput ? L"屏保期间忽略本机键鼠，本机按 Ctrl+Esc 可退出。" :
            L"屏保期间两端均可操作。本机按 Ctrl+Esc 可退出。");
    const bool missing = v.customImage && !v.thumbnail;
    if (thumbnail != v.thumbnail || missingThumbnail != missing) {
        thumbnail = v.thumbnail;
        missingThumbnail = missing;
        InvalidateRect(GetDlgItem(dialog, IDC_PRIVACY_THUMB), nullptr, FALSE);
    }
    caption(dialog, IDC_PRIVACY_LABEL, v.privacyState == PrivacyState::Preview ? L"试显中" :
            shieldOn ? L"屏保已开启" : L"屏保图片");
    caption(dialog, IDC_PRIVACY_NAME, v.privacyName);
    EnableWindow(GetDlgItem(dialog, IDC_PRIVACY_RESET), v.customImage);
    EnableWindow(GetDlgItem(dialog, IDC_PRIVACY_PREVIEW), !shieldOn);
    caption(dialog, IDC_PRIVACY_ACTION, shieldOn ? L"关闭屏保" : L"开启屏保");
    EnableWindow(GetDlgItem(dialog, IDC_PRIVACY_ACTION), shieldOn || desktopPeriod != 0);
    caption(dialog, IDC_FEEDBACK, !desktopPeriod && !shieldOn && v.privacyNotice.empty()
            ? L"连接 AirHand 桌面后可开启屏保。现在可以试显 5 秒。" : v.privacyNotice);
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
        selectPage(page);
        SetFocus(GetDlgItem(dialog, page == Page::Privacy ? IDC_PRIVACY_PAGE :
                            page == Page::Settings ? IDC_SETTINGS : IDC_OVERVIEW));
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
        if (navigation(id)) {
            const Page next = id == IDC_OVERVIEW ? Page::Overview :
                              id == IDC_SETTINGS ? Page::Settings : Page::Privacy;
            if (next != page) selectPage(next);
        } else if (id == IDC_PAUSE) {
            change({id});
        } else if (id == IDC_QUICK_PRIVACY && !shieldOn && !desktopPeriod) {
            SetFocus(GetDlgItem(dialog, IDC_PRIVACY_PAGE));
            selectPage(Page::Privacy);
        } else if (id == IDC_QUICK_PRIVACY || id == IDC_PRIVACY_ACTION) {
            change({IDC_PRIVACY_ACTION, !shieldOn, {}, desktopPeriod});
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
        if ((wp == IDC_RATE || wp == IDC_TARGET || wp == IDC_SIZE_VALUE) && lp) {
            paintMetric(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
            return TRUE;
        }
        if (wp == IDC_PRIVACY_THUMB && lp) {
            const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            fill(item.hDC, item.rcItem, theme(dark, highContrast).page);
            const auto dc = SaveDC(item.hDC);
            const auto radius = MulDiv(16, GetDpiForWindow(dialog), 96);
            auto rounded = CreateRoundRectRgn(0, 0, item.rcItem.right + 1, item.rcItem.bottom + 1, radius, radius);
            if (rounded) {
                ExtSelectClipRgn(item.hDC, rounded, RGN_AND);
                DeleteObject(rounded);
            }
            drawPrivacyImage(item.hDC, item.rcItem, thumbnail.get(), true, missingThumbnail);
            if (dc) RestoreDC(item.hDC, dc);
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
        const bool card = id == IDC_STATE || id == IDC_ROUTE || id == IDC_SAVER_LABEL;
        const bool sidebar = id == IDC_BRAND || id == IDC_VERSION;
        const bool secondary = id == IDC_VERSION || id == IDC_RESULT || id == IDC_FEEDBACK ||
            id == IDC_PRIVACY_NAME || id == IDC_INPUT_HINT || id == IDC_CURSOR_HINT || id == IDC_STARTUP_HINT ||
            id == IDC_MODE_HINT || id == IDC_TARGET_LABEL || id == IDC_RATE_LABEL || id == IDC_SIZE_LABEL ||
            id == IDC_SHIELD_STATUS;
        const auto bg = card ? t.card : sidebar ? t.rail : t.page;
        const auto fg = card ? (id == IDC_STATE ? t.onCard : t.subCard) : secondary ? t.muted : t.ink;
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
