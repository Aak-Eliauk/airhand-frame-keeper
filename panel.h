#pragma once
#include "keeper.h"
#include "panel_ids.h"
#include "privacy.h"
#include <commctrl.h>

enum class Mode { Auto, Manual, Paused };
inline constexpr int markerSizes[]{1, 4, 8, 16}, markerRates[]{defaultFps, 30, 60, 120};
inline constexpr const wchar_t* modeNames[]{L"随会话自动启停", L"手动持续补帧", L"暂停"};
struct DisplayChoice { std::wstring name, label; };
std::vector<DisplayChoice> displayChoices(const std::vector<Display>& screens, const std::wstring& selected);
void menuChoice(HMENU menu, UINT id, const std::wstring& label, bool checked);

struct PanelView {
    Mode mode{};
    int size{}, fps{}, effectiveSize{}, effectiveFps{};
    bool active{}, hasDisplay{}, renderError{}, measuring{}, updating{}, installed{}, startup{}, sessionPaused{};
    HostView host;
    Traffic policy{};
    std::wstring status, device, measured, notice, privacyNotice;
    PrivacyState privacyState{PrivacyState::Off};
    bool customImage{}, guardLocalInput{true}, hideCursor{};
    std::wstring privacyName;
    std::shared_ptr<const PrivacyImage> thumbnail;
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
    enum class Page { Overview, Settings, Privacy };
    Read read;
    Change change;
    const std::atomic<int>& rate;
    HWND dialog{}, hot{};
    std::shared_ptr<const PrivacyImage> thumbnail;
    bool missingThumbnail{};
    Page page{Page::Overview};
    bool active{}, availableSaver{}, highContrast{}, dark{}, rateTimer{}, paused{}, shieldOn{};
    uint64_t desktopPeriod{};
    COLORREF statusDot{};
    uint64_t group{};
    std::vector<DisplayChoice> displayOptions;
    std::wstring selectedDisplay;
    HFONT headingFont{}, mediumFont{}, metricFont{}, smallFont{}, brandFont{}, statusFont{};
    ULONG_PTR graphicsToken{};
    static INT_PTR CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK buttonProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    INT_PTR handle(UINT, WPARAM, LPARAM);
    void selectPage(Page);
    void chooseDisplay();
    void refreshRate();
    void refreshSettings(const PanelView&);
    void refreshPrivacy(const PanelView&);
    void paintMetric(const DRAWITEMSTRUCT&);
    void timer();
    void fonts();
    void clearFonts();
    bool palette(bool force);
    void paint(HDC);
    void button(HWND, HDC);
};
