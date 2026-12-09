#include "keeper.h"
#include <aclapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>

int desktopCount(const std::string& json) {
    using namespace winrt::Windows::Data::Json;
    try {
        auto controllers = JsonObject::Parse(winrt::to_hstring(json))
            .GetNamedObject(L"host").GetNamedArray(L"controllers");
        int count = 0;
        for (const auto& controller : controllers) {
            if (!controller.GetObject().GetNamedBoolean(L"terminal")) ++count;
        }
        return count;
    } catch (const winrt::hresult_error&) {
        return -1;
    }
}

namespace {
bool officialOwner(HANDLE pipe) {
    PSID owner{};
    PSECURITY_DESCRIPTOR descriptor{};
    if (GetSecurityInfo(pipe, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION,
                        &owner, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;
    const bool trusted = owner && (IsWellKnownSid(owner, WinLocalSystemSid) ||
                                    IsWellKnownSid(owner, WinBuiltinAdministratorsSid));
    LocalFree(descriptor);
    return trusted;
}

void readUpdates(HANDLE pipe, HANDLE stop, const std::function<void(int)>& publish) {
    winrt::handle ready{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!ready) return;
    const HANDLE waits[]{stop, ready.get()};
    constexpr size_t maxLine = 256 * 1024;
    std::string pending;
    char block[4096];
    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
        OVERLAPPED op{};
        op.hEvent = ready.get();
        ResetEvent(ready.get());
        DWORD bytes{};
        if (!ReadFile(pipe, block, sizeof block, &bytes, &op)) {
            if (GetLastError() != ERROR_IO_PENDING) break;
            if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
                CancelIoEx(pipe, &op);
                GetOverlappedResult(pipe, &op, &bytes, TRUE);
                break;
            }
            if (!GetOverlappedResult(pipe, &op, &bytes, FALSE)) break;
        }
        if (!bytes) break;
        pending.append(block, bytes);
        size_t consumed = 0;
        for (;;) {
            const auto end = pending.find('\n', consumed);
            if (end == std::string::npos) break;
            if (end - consumed > maxLine) return;
            publish(desktopCount(pending.substr(consumed, end - consumed)));
            consumed = end + 1;
        }
        pending.erase(0, consumed);
        if (pending.size() > maxLine) break;
    }
}
}

void watchHost(HANDLE stop, const std::function<void(int)>& publish) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        DWORD session{};
        if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) return;
        const auto name = std::wstring(L"\\\\.\\pipe\\airhand-host-") + std::to_wstring(session);
        int last = -2;
        auto changed = [&](int count) {
            if (count != last) { last = count; publish(count); }
        };
        DWORD retry = 1000;
        while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
            // The service pushes the initial snapshot and later changes. No command is sent.
            const HANDLE raw = CreateFileW(name.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
            if (raw != INVALID_HANDLE_VALUE) {
                winrt::handle pipe{raw};
                if (officialOwner(pipe.get())) {
                    retry = 1000;
                    readUpdates(pipe.get(), stop, changed);
                }
            }
            changed(-1);
            if (WaitForSingleObject(stop, retry) != WAIT_TIMEOUT) break;
            retry = (std::min)(retry * 2, 8000UL);
        }
        winrt::uninit_apartment();
    } catch (const winrt::hresult_error&) {
        publish(-1);
    }
}
