#pragma once
#include "keeper.h"
#include "panel_ids.h"

enum class Mode { Auto, Manual, Paused };
inline constexpr int markerSizes[]{1, 4, 8, 16}, markerRates[]{defaultFps, 30, 60, 120};

struct PanelView {
    Mode mode{};
    int size{}, fps{}, effectiveSize{}, effectiveFps{};
    bool active{}, hasDisplay{}, renderError{}, measuring{}, updating{}, installed{}, startup{};
    HostView host;
    Traffic policy{};
    std::wstring status, device, measured, notice;
    std::vector<Display> screens;
};

struct PanelChoice {
    int control;
    int value{};
    std::wstring device;
    uint64_t group{};
};

class Panel {
public:
    using Read = std::function<PanelView()>;
    using Change = std::function<void(const PanelChoice&)>;
    Panel(Read read, Change change, const std::atomic<int>& rate)
        : read(std::move(read)), change(std::move(change)), rate(rate) {}
    ~Panel();
    bool open();
    void refresh();
    HWND window() const { return dialog; }
private:
    Read read;
    Change change;
    const std::atomic<int>& rate;
    HWND dialog{};
    bool settings{}, active{}, availableSaver{}, highContrast{};
    uint64_t group{};
    std::vector<std::wstring> displayNames, displayLabels;
    HFONT headingFont{}, mediumFont{}, metricFont{};
    static INT_PTR CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    INT_PTR handle(UINT, WPARAM, LPARAM);
    void selectPage(bool);
    void selectControl(int);
    void refreshRate();
    void timer();
    void fonts();
    void clearFonts();
    void palette();
    void paint(HDC);
    void navigation(const DRAWITEMSTRUCT&);
    COLORREF background(bool rail) const;
};
