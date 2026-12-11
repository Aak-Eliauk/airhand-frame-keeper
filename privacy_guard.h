#pragma once
#include "keeper.h"
#include <array>

enum class InputAction { Pass, Ignore, Exit };
class LocalInputFilter {
public:
    explicit LocalInputFilter(std::array<bool, 256> held = {}, bool blockLocal = true);
    InputAction key(UINT vk, bool injected, bool released);
    InputAction mouse(WPARAM msg, DWORD data, bool injected);
private:
    struct Modifier {
        bool left{}, right{};
        bool down() const { return left || right; }
    };
    std::array<bool, 256> heldAtStart;
    Modifier control, alt, shift, windows;
    bool blockLocal, escapeDown{}, exitOnEscapeUp{};
    bool release(UINT vk);
};

// Runs only for the lifetime of a manually activated privacy screen.
class PrivacyGuard {
public:
    static constexpr int escapeId = 71;
    static constexpr UINT shortcutMessage = WM_APP + 49;
    ~PrivacyGuard() { stop(); }
    bool start(HWND owner, bool guardInput);
    bool running() const;
    bool setCursorHidden(bool hide);
    bool cursorHidden() const { return hidden; }
    DWORD processId() const { return child ? GetProcessId(child.get()) : 0; }
    UINT exitKey() const;
    void stop();
private:
    winrt::handle child, finish, restoreOnExit;
    bool hidden{};
};

int runPrivacyGuard(int argc, wchar_t** argv);
