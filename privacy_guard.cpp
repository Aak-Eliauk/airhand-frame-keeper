#include "privacy_guard.h"
#include <cerrno>
#include <magnification.h>
#include <shellapi.h>

#pragma comment(lib, "Magnification.lib")

namespace {
std::wstring desktopName(HANDLE object) {
    DWORD size{};
    GetUserObjectInformationW(object, UOI_NAME, nullptr, 0, &size);
    if (!size || size > 65536) return {};
    std::vector<wchar_t> name(size / sizeof(wchar_t) + 1);
    return GetUserObjectInformationW(object, UOI_NAME, name.data(), size, &size) ? name.data() : L"";
}
std::wstring executable(HANDLE process) {
    std::wstring path(32768, L'\0');
    DWORD length = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &length)) return {};
    path.resize(length);
    return path;
}
HANDLE numberHandle(const wchar_t* s) {
    if (!*s || wcsspn(s, L"0123456789") != wcslen(s)) return nullptr;
    errno = 0;
    auto n = wcstoull(s, nullptr, 10);
    return errno || !n ? nullptr : reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(n));
}

}
LocalInputFilter::LocalInputFilter(std::array<bool, 256> held, bool block) : heldAtStart(held), blockLocal(block) {}
bool LocalInputFilter::release(UINT vk) {
    if (vk >= heldAtStart.size() || !heldAtStart[vk]) return false;
    heldAtStart[vk] = false;
    return true;
}
InputAction LocalInputFilter::key(UINT vk, bool injected, bool up) {
    if (vk == VK_CONTROL) vk = VK_LCONTROL;
    else if (vk == VK_SHIFT) vk = VK_LSHIFT;
    else if (vk == VK_MENU) vk = VK_LMENU;
    if (injected) {
        if (up) release(vk); // An initially held key may have belonged to the controller.
        return InputAction::Pass;
    }
    switch (vk) {
    case VK_LCONTROL: control.left = !up; break;
    case VK_RCONTROL: control.right = !up; break;
    case VK_LMENU: alt.left = !up; break;
    case VK_RMENU: alt.right = !up; break;
    case VK_LSHIFT: shift.left = !up; break;
    case VK_RSHIFT: shift.right = !up; break;
    case VK_LWIN: windows.left = !up; break;
    case VK_RWIN: windows.right = !up; break;
    }
    if (vk == VK_ESCAPE) {
        // Swallow both edges and repeats of the local chord, including when other local input is allowed.
        // Only a physical Ctrl observed during this screen counts. A remote held modifier cannot arm it.
        if (!up && !escapeDown && !heldAtStart[VK_ESCAPE]) {
            const bool extra = alt.down() || shift.down() || windows.down() || heldAtStart[VK_LMENU] ||
                heldAtStart[VK_RMENU] || heldAtStart[VK_LSHIFT] || heldAtStart[VK_RSHIFT] ||
                heldAtStart[VK_LWIN] || heldAtStart[VK_RWIN];
            exitOnEscapeUp = control.down() && !extra;
        }
        escapeDown = !up;
        if (exitOnEscapeUp) {
            if (!up) return InputAction::Ignore;
            exitOnEscapeUp = false;
            return InputAction::Exit;
        }
    }
    if (blockLocal && !up && vk == VK_F11 && control.down() && alt.down()) return InputAction::Exit;
    const bool releaseHeldKey = up && release(vk);
    return !blockLocal || releaseHeldKey ? InputAction::Pass : InputAction::Ignore;
}
InputAction LocalInputFilter::mouse(WPARAM msg, DWORD data, bool injected) {
    if (injected || !blockLocal) return InputAction::Pass;
    UINT released{};
    switch (msg) {
    case WM_LBUTTONUP: released = VK_LBUTTON; break;
    case WM_RBUTTONUP: released = VK_RBUTTON; break;
    case WM_MBUTTONUP: released = VK_MBUTTON; break;
    case WM_XBUTTONUP: released = HIWORD(data) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; break;
    }
    return released && release(released) ? InputAction::Pass : InputAction::Ignore;
}

namespace {
// The hook thread owns this object. No input is recorded or sent to the parent.
thread_local LocalInputFilter* input{};
thread_local HWND ownerWindow{};

LRESULT CALLBACK keyboard(int code, WPARAM msg, LPARAM data) {
    if (code != HC_ACTION || !input) return CallNextHookEx(nullptr, code, msg, data);
    const auto& k = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
    const auto action = input->key(k.vkCode, (k.flags & LLKHF_INJECTED) != 0, msg == WM_KEYUP || msg == WM_SYSKEYUP);
    if (action == InputAction::Exit) {
        PostMessageW(ownerWindow, PrivacyGuard::shortcutMessage, k.vkCode, GetCurrentProcessId());
        PostQuitMessage(static_cast<int>(k.vkCode));
    }
    return action == InputAction::Pass ? CallNextHookEx(nullptr, code, msg, data) : 1;
}
LRESULT CALLBACK mouse(int code, WPARAM msg, LPARAM data) {
    if (code != HC_ACTION || !input) return CallNextHookEx(nullptr, code, msg, data);
    const auto& m = *reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
    const auto action = input->mouse(msg, m.mouseData, (m.flags & LLMHF_INJECTED) != 0);
    return action == InputAction::Pass ? CallNextHookEx(nullptr, code, msg, data) : 1;
}
struct DesktopEffects {
    HHOOK keys{}, pointer{};
    HANDLE restoreOnExit{};
    ~DesktopEffects() {
        if (keys) UnhookWindowsHookEx(keys);
        if (pointer) UnhookWindowsHookEx(pointer);
        input = nullptr;
        // A terminating parent may not have had a chance to show the cursor itself.
        if (WaitForSingleObject(restoreOnExit, 0) == WAIT_OBJECT_0 && MagInitialize()) {
            MagShowSystemCursor(TRUE);
            MagUninitialize();
        }
    }
};
}

bool PrivacyGuard::start(HWND owner, bool guardInput) {
    if (child) return false;
    const auto app = executable(GetCurrentProcess());
    auto station = desktopName(GetProcessWindowStation());
    auto desktop = desktopName(GetThreadDesktop(GetCurrentThreadId()));
    if (app.empty() || station.empty() || desktop.empty()) return false;
    desktop = station + L"\\" + desktop;
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    winrt::handle parent, ready{CreateEventW(&inherit, TRUE, FALSE, nullptr)};
    finish.attach(CreateEventW(&inherit, TRUE, FALSE, nullptr));
    restoreOnExit.attach(CreateEventW(&inherit, TRUE, FALSE, nullptr));
    if (!ready || !finish || !restoreOnExit || !DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(),
            parent.put(), SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0)) return false;
    HANDLE handles[]{parent.get(), finish.get(), ready.get(), restoreOnExit.get()};
    SIZE_T bytes{};
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    if (!bytes) return false;
    std::vector<BYTE> storage(bytes);
    auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(list, 1, 0, &bytes)) return false;
    struct Attributes { LPPROC_THREAD_ATTRIBUTE_LIST list; ~Attributes(){ DeleteProcThreadAttributeList(list); } } attrs{list};
    if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof handles,
                                   nullptr, nullptr)) return false;
    auto cmd = L"\"" + app + L"\" --privacy-guard";
    for (auto handle : handles) cmd += L" " + std::to_wstring(reinterpret_cast<UINT_PTR>(handle));
    cmd += L" " + std::to_wstring(reinterpret_cast<UINT_PTR>(owner));
    cmd += guardInput ? L" 1" : L" 0";
    STARTUPINFOEXW info{};
    info.StartupInfo.cb = sizeof info;
    info.StartupInfo.lpDesktop = desktop.data();
    // A background GUI process otherwise temporarily changes the desktop pointer to AppStarting.
    info.StartupInfo.dwFlags = STARTF_FORCEOFFFEEDBACK;
    info.lpAttributeList = list;
    PROCESS_INFORMATION proc{};
    if (!CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, TRUE,
            EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr, &info.StartupInfo, &proc)) return false;
    CloseHandle(proc.hThread);
    child.attach(proc.hProcess);
    HANDLE waits[]{child.get(), ready.get()};
    if (WaitForMultipleObjects(2, waits, FALSE, 4000) == WAIT_OBJECT_0 + 1) return true;
    stop();
    return false;
}
bool PrivacyGuard::running() const {
    return child && WaitForSingleObject(child.get(), 0) == WAIT_TIMEOUT;
}
bool PrivacyGuard::setCursorHidden(bool hide) {
    if (hide == hidden) return true;
    if (hide) {
        if (!running() || !MagInitialize()) return false;
        // Arm the watchdog before changing system visibility, including during a live setting change.
        if (!SetEvent(restoreOnExit.get()) || !MagShowSystemCursor(FALSE)) {
            ResetEvent(restoreOnExit.get());
            MagUninitialize();
            return false;
        }
    } else {
        if (!MagShowSystemCursor(TRUE)) return false;
        ResetEvent(restoreOnExit.get());
        MagUninitialize();
    }
    hidden = hide;
    return true;
}
UINT PrivacyGuard::exitKey() const {
    DWORD code{};
    return child && GetExitCodeProcess(child.get(), &code) && (code == VK_ESCAPE || code == VK_F11) ? code : 0;
}
void PrivacyGuard::stop() {
    if (child) {
        setCursorHidden(false);
        SetEvent(finish.get());
        auto waited = WaitForSingleObject(child.get(), 2000);
        if (waited == WAIT_TIMEOUT) {
            // This is exclusively the guard process created above. Its low-level hooks are removed on exit.
            TerminateProcess(child.get(), 3);
            WaitForSingleObject(child.get(), 2000);
        }
        if (hidden) {
            MagShowSystemCursor(TRUE);
            MagUninitialize();
            hidden = false;
        }
        child.close();
    }
    finish.close();
    restoreOnExit.close();
}

int runPrivacyGuard(int argc, wchar_t** argv) {
    if (argc != 8 || (wcscmp(argv[7], L"1") && wcscmp(argv[7], L"0"))) return 2;
    const auto parent = numberHandle(argv[2]), finish = numberHandle(argv[3]), ready = numberHandle(argv[4]);
    const auto restoreOnExit = numberHandle(argv[5]);
    const auto owner = reinterpret_cast<HWND>(numberHandle(argv[6]));
    DWORD pid{}, info{};
    const auto us = executable(GetCurrentProcess());
    if (!GetWindowThreadProcessId(owner, &pid) || GetProcessId(parent) != pid || us.empty() ||
        _wcsicmp(us.c_str(), executable(parent).c_str()) ||
        !GetHandleInformation(finish, &info) || !GetHandleInformation(ready, &info) ||
        !GetHandleInformation(restoreOnExit, &info)) return 2;
    HANDLE waits[]{parent, finish};
    if (WaitForMultipleObjects(2, waits, FALSE, 0) != WAIT_TIMEOUT) return 2;
    LocalInputFilter local;
    DesktopEffects effects;
    effects.restoreOnExit = restoreOnExit;
    const bool blockLocal = *argv[7] == L'1';
    std::array<bool, 256> held{};
    for (UINT key = 1; key < held.size(); ++key) held[key] = (GetAsyncKeyState(key) & 0x8000) != 0;
    local = LocalInputFilter(held, blockLocal);
    input = &local;
    ownerWindow = owner;
    auto module = GetModuleHandleW(nullptr);
    effects.keys = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, module, 0);
    if (!effects.keys) return 2;
    if (blockLocal) {
        effects.pointer = SetWindowsHookExW(WH_MOUSE_LL, mouse, module, 0);
        if (!effects.pointer) return 2;
    }
    if (!SetEvent(ready)) return 2;
    // The inherited process handle also signals on a crash or forced exit of the tray process.
    for (;;) {
        auto result = MsgWaitForMultipleObjectsEx(2, waits, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result != WAIT_OBJECT_0 + 2) return result == WAIT_FAILED ? 3 : 0;
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) return static_cast<int>(message.wParam);
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}
