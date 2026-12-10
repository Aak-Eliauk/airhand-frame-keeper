#include "panel_tools.h"
#include "update.h"
#include <cstring>

namespace {
constexpr wchar_t badgeClass[] = L"AirHandFrameKeeper.DisplayBadge";

std::wstring identifyLabel(const std::wstring& device, size_t ordinal) {
    const auto pos = device.rfind(L"DISPLAY");
    if (pos != device.npos) {
        const auto number = device.substr(pos + 7);
        if (!number.empty() && number.find_first_not_of(L"0123456789") == number.npos)
            return L"显示器 " + number;
    }
    return L"显示器 " + std::to_wstring(ordinal);
}
}

std::wstring diagnosticSummary(const PanelView& v, int tenths) {
    // Assemble from numeric fields and fixed labels only. Never append status, logs or device names.
    std::wstring out = L"AirHand Frame Keeper v" + std::wstring(updates::version);
    out += L"\r\n模式：" + std::wstring(modeNames[static_cast<int>(v.mode)]);
    out += L"\r\n补帧状态：";
    out += v.sessionPaused ? L"仅暂停本次连接" : v.renderError ? L"绘制出错" :
           v.active ? L"运行中" : v.mode == Mode::Paused ? L"已暂停" : L"待命";
    out += L"\r\n目标：" + std::to_wstring(v.fps) + L" FPS，" + std::to_wstring(v.size) + L"×" + std::to_wstring(v.size);
    out += L"\r\n生效：";
    if (v.active) {
        out += std::to_wstring(v.effectiveFps) + L" FPS，" + std::to_wstring(v.effectiveSize) + L"×" +
               std::to_wstring(v.effectiveSize);
    } else out += L"当前未补帧";
    wchar_t hz[32]{};
    swprintf_s(hz, L"%.1f Hz", v.active ? tenths / 10.0 : 0.0);
    out += L"\r\n实际提交：" + std::wstring(hz);
    out += L"\r\n所选显示器：";
    if (auto d = selectDisplay(v.screens, v.device)) {
        out += std::to_wstring(d->bounds.right - d->bounds.left) + L"×" + std::to_wstring(d->bounds.bottom - d->bounds.top);
        if (d->refresh > 1) out += L" @ " + std::to_wstring(d->refresh) + L" Hz";
    } else out += L"离线";
    out += L"\r\n桌面会话：";
    if (v.host.desktops < 0) return out + L"状态未知";
    out += std::to_wstring(v.host.desktops);
    if (v.host.desktops > 0) {
        out += L"（直连 " + std::to_wstring(v.host.direct) + L"，中转 " + std::to_wstring(v.host.relay) +
               L"，路径未知 " + std::to_wstring(v.host.desktops - v.host.direct - v.host.relay) + L"）";
        if (v.host.relay > 0) {
            out += L"\r\n中转类型：";
            out += v.host.server == Server::UpstreamDefault ? L"默认公共中转" :
                   v.host.server == Server::Other ? L"其他中转" : L"未知";
        }
    }
    return out;
}

bool copyDiagnosticText(HWND owner, const std::wstring& text) {
    if (!owner) return false;
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    auto block = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!block) return false;
    auto dest = GlobalLock(block);
    if (!dest) { GlobalFree(block); return false; }
    std::memcpy(dest, text.c_str(), bytes);
    GlobalUnlock(block);
    bool copied = false;
    if (OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, block);
        CloseClipboard();
    }
    if (!copied) GlobalFree(block);
    return copied;
}

DisplayBadge::~DisplayBadge() {
    if (window) DestroyWindow(window);
}
bool DisplayBadge::show(HWND owner, const Display& d, size_t ordinal) {
    if (!owner) return false;
    if (window) DestroyWindow(window);
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpszClassName = badgeClass;
    cls.lpfnWndProc = proc;
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    const auto& r = d.bounds;
    const int x = r.left + (r.right - r.left) / 2, y = r.top + (r.bottom - r.top) / 2;
    auto w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
            badgeClass, identifyLabel(d.name, ordinal).c_str(), WS_POPUP, x, y, 1, 1, owner, nullptr, instance, this);
    if (!w) return false;
    const auto dpi = GetDpiForWindow(w);
    const int width = (std::min)(int(r.right - r.left), MulDiv(172, dpi, 96));
    const int height = (std::min)(int(r.bottom - r.top), MulDiv(64, dpi, 96));
    if (!SetLayeredWindowAttributes(w, 0, 246, LWA_ALPHA) || !SetTimer(w, 1, 2000, nullptr) ||
        !SetWindowPos(w, HWND_TOPMOST, x - width / 2, y - height / 2, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
        DestroyWindow(w);
        return false;
    }
    return true;
}
LRESULT CALLBACK DisplayBadge::proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<DisplayBadge*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    switch (msg) {
    case WM_NCCREATE:
        self = static_cast<DisplayBadge*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->window = w;
        break;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(w, &ps);
        RECT rect{};
        GetClientRect(w, &rect);
        SetDCBrushColor(dc, RGB(35, 43, 40));
        FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(246, 249, 247));
        auto font = CreateFontW(-MulDiv(17, GetDpiForWindow(w), 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        auto old = SelectObject(dc, font ? static_cast<HGDIOBJ>(font) : GetStockObject(DEFAULT_GUI_FONT));
        wchar_t text[64]{};
        GetWindowTextW(w, text, ARRAYSIZE(text));
        DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);
        if (font) DeleteObject(font);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_TIMER:
    case WM_DISPLAYCHANGE:
        DestroyWindow(w);
        return 0;
    case WM_NCDESTROY:
        if (self) self->window = nullptr;
        break;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
