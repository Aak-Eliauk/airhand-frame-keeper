#pragma once
#include "panel.h"

std::wstring diagnosticSummary(const PanelView& view, int submittedTenths);
bool copyDiagnosticText(HWND owner, const std::wstring& text);

class DesktopPopups {
public:
    static constexpr UINT privacyNoticeMs = 4000;
    DesktopPopups() = default;
    DesktopPopups(const DesktopPopups&) = delete;
    DesktopPopups& operator=(const DesktopPopups&) = delete;
    bool identify(HWND owner, const Display& screen, size_t ordinal);
    bool privacyClosed(HWND owner, const std::vector<Display>& screens, const std::wstring& reason);
    void clear();
    ~DesktopPopups() { clear(); }
private:
    std::vector<HWND> windows;
    std::wstring detail;
    bool show(HWND owner, const RECT& area, const std::wstring& title);
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
};
