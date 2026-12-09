#pragma once
#include "update.h"
#include <windows.h>
#include <thread>

class UpdateUI {
public:
    ~UpdateUI();
    void check(HWND window);
    void complete(HWND receiver, HWND window);
    bool busy() const { return working; }
    static constexpr UINT message = WM_APP + 8;
private:
    std::thread worker;
    std::atomic_bool cancel{};
    bool working{}, gettingPackage{}, portable{};
    std::optional<updates::Release> release;
    std::optional<std::string> package;
};
