#include "keeper.h"
#include <algorithm>

bool validSize(int n) { return n == 1 || n == 4 || n == 8 || n == 16; }
bool validFps(int n) { return n == defaultFps || n == 30 || n == 60 || n == 120; }
int64_t ticks() { LARGE_INTEGER v; QueryPerformanceCounter(&v); return v.QuadPart; }
int64_t frequency() {
    static const auto value = [] { LARGE_INTEGER v; QueryPerformanceFrequency(&v); return v.QuadPart; }();
    return value;
}

namespace {
BOOL CALLBACK addDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM context) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof info;
    if (GetMonitorInfoW(monitor, &info)) {
        DEVMODEW mode{};
        mode.dmSize = sizeof mode;
        EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);
        auto list = reinterpret_cast<std::vector<Display>*>(context);
        list->push_back({monitor, info.rcMonitor, info.szDevice, mode.dmDisplayFrequency,
                         (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
    }
    return TRUE;
}

LRESULT CALLBACK overlayProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    } else if (msg == WM_SETFOCUS) {
        auto n = reinterpret_cast<std::atomic<unsigned>*>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (n) ++*n;
    }
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(w, msg, wp, lp);
}

class Marker {
public:
    HWND overlay{};
    bool open(std::atomic<unsigned>& focusEvents) {
        const auto instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = overlayProc;
        wc.hInstance = instance;
        wc.lpszClassName = L"AirHandFrameKeeper.Pixel";
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1,
                nullptr, nullptr, instance, &focusEvents);
        if (!overlay) return false;
        dc_ = CreateCompatibleDC(nullptr);
        if (!dc_) return false;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = 16;
        bi.bmiHeader.biHeight = -16;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        dib_ = CreateDIBSection(dc_, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits_), nullptr, 0);
        if (!dib_) return false;
        original_ = SelectObject(dc_, dib_);
        return original_ && original_ != HGDI_ERROR;
    }
    bool paint(const DrawPlan& p, unsigned sequence, bool show) {
        // An odd cycle avoids a two-colour pattern aliasing to a constant at half rate.
        const unsigned grey = 48 + ((sequence % 31) * 13 % 31) * 2;
        const uint32_t pixel = 0xff000000 | (grey * 0x010101);
        for (int y = 0; y < p.size; ++y) std::fill_n(bits_ + y * 16, p.size, pixel);
        POINT dest{p.x, p.y}, source{};
        SIZE size{p.size, p.size};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (!UpdateLayeredWindow(overlay, nullptr, &dest, &size, dc_, &source, 0, &blend, ULW_ALPHA))
            return false;
        return !show || SetWindowPos(overlay, HWND_TOPMOST, p.x, p.y, p.size, p.size,
                                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    ~Marker() {
        if (overlay) DestroyWindow(overlay);
        if (original_ && original_ != HGDI_ERROR) SelectObject(dc_, original_);
        if (dib_) DeleteObject(dib_);
        if (dc_) DeleteDC(dc_);
    }
private:
    HDC dc_{};
    HBITMAP dib_{};
    HGDIOBJ original_{};
    uint32_t* bits_{};
};
}

std::vector<Display> displays() {
    std::vector<Display> result;
    EnumDisplayMonitors(nullptr, nullptr, addDisplay, reinterpret_cast<LPARAM>(&result));
    return result;
}
const Display* selectDisplay(const std::vector<Display>& list, const std::wstring& name) {
    for (const auto& d : list)
        if (name.empty() ? d.primary : d.name == name) return &d;
    return nullptr;
}

Renderer::Renderer(HANDLE stop) : stop_(stop), changed_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
    if (!changed_) winrt::throw_last_error();
    thread_ = std::thread(&Renderer::run, this);
}
Renderer::~Renderer() {
    SetEvent(stop_);
    if (thread_.joinable()) thread_.join();
}
void Renderer::configure(const DrawPlan& next) {
    std::lock_guard lock(mutex_);
    if (plan_ == next) return;
    plan_ = next;
    SetEvent(changed_.get());
}

void Renderer::run() {
    Marker marker;
    if (!marker.open(focusEvents)) { error = GetLastError(); if (!error) error = ERROR_NOT_READY; return; }
    window = marker.overlay;
    winrt::handle timer{CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                               TIMER_MODIFY_STATE | SYNCHRONIZE)};
    if (!timer) timer.attach(CreateWaitableTimerW(nullptr, FALSE, nullptr));
    if (!timer) { error = GetLastError(); return; }
    const HANDLE waits[]{stop_, changed_.get(), timer.get()};
    const auto hz = frequency();
    DrawPlan p;
    bool first = true;
    unsigned sequence = 0;
    int64_t due{}, sampleStart{};
    uint64_t startCount{};
    for (;;) {
        const DWORD count = p.active ? 3 : 2;
        const DWORD ready = MsgWaitForMultipleObjectsEx(count, waits, INFINITE, QS_ALLINPUT,
                                                         MWMO_INPUTAVAILABLE);
        if (ready == WAIT_OBJECT_0) break;
        if (ready == WAIT_FAILED) { error = GetLastError(); break; }
        if (ready == WAIT_OBJECT_0 + count) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            continue;
        }
        if (ready == WAIT_OBJECT_0 + 1) {
            { std::lock_guard lock(mutex_); p = plan_; }
            CancelWaitableTimer(timer.get());
            tenthsHz = 0;
            error = 0;
            first = true;
            if (!p.active) { ShowWindow(marker.overlay, SW_HIDE); continue; }
            due = sampleStart = ticks();
            startCount = submitted.load();
        }
        if (!marker.paint(p, sequence++, first)) {
            error = GetLastError();
            if (!error) error = ERROR_WRITE_FAULT;
            ShowWindow(marker.overlay, SW_HIDE);
            p.active = false;
            tenthsHz = 0;
            continue;
        }
        first = false;
        const auto n = ++submitted;
        const auto now = ticks();
        if (now - sampleStart >= hz) {
            tenthsHz = static_cast<int>((n - startCount) * 10.0 * hz / (now - sampleStart) + 0.5);
            startCount = n;
            sampleStart = now;
        }
        const auto interval = (hz + p.fps / 2) / p.fps;
        due += interval;
        if (due <= now) due += (1 + (now - due) / interval) * interval;
        LARGE_INTEGER remaining{};
        remaining.QuadPart = -(std::max)(1LL, (due - now) * 10000000LL / hz);
        if (!SetWaitableTimer(timer.get(), &remaining, 0, nullptr, nullptr, FALSE)) {
            error = GetLastError(); break;
        }
    }
    window = nullptr;
    tenthsHz = 0;
}
