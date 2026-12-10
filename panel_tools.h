#pragma once
#include "panel.h"

std::wstring diagnosticSummary(const PanelView& view, int submittedTenths);
bool copyDiagnosticText(HWND owner, const std::wstring& text);

class DisplayBadge {
public:
    bool show(HWND owner, const Display& screen, size_t ordinal);
    ~DisplayBadge();
private:
    HWND window{};
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
};
