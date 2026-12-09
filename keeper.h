#pragma once
#include <windows.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "traffic.h"

struct Display {
    HMONITOR monitor{};
    RECT bounds{};
    std::wstring name;
    DWORD refresh{};
    bool primary{};
};
std::vector<Display> displays();
const Display* selectDisplay(const std::vector<Display>& list, const std::wstring& name);
bool validSize(int size);
bool validFps(int fps);
inline constexpr int defaultFps = 15;
int64_t ticks();
int64_t frequency();

// A negative count means the host status is unavailable or unrecognised.
void watchHost(HANDLE stop, const std::function<void(const HostView&)>& publish);

struct DrawPlan {
    bool active{};
    LONG x{}, y{};
    int size{1}, fps{defaultFps};
    bool operator==(const DrawPlan&) const = default;
};

class Renderer {
public:
    explicit Renderer(HANDLE stop);
    ~Renderer();
    void configure(const DrawPlan& next);
    std::atomic<uint64_t> submitted{};
    std::atomic<int> tenthsHz{};
    std::atomic<DWORD> error{};
    std::atomic<unsigned> focusEvents{};
    std::atomic<HWND> window{};
private:
    void run();
    HANDLE stop_;
    winrt::handle changed_;
    std::mutex mutex_;
    DrawPlan plan_;
    std::thread thread_;
};

struct Measurement {
    HRESULT hr{E_FAIL};
    double seconds{}, submittedHz{}, desktopHz{}, pixelHz{};
    unsigned frames{}, changes{};
};
Measurement measurePixel(const Display& display, int seconds, HANDLE cancel,
                         const std::atomic<uint64_t>& submitted);
