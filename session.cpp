#include "keeper.h"
#include <aclapi.h>
#include <memory>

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

// AirHand's agent writes its selector decisions with OutputDebugStringW. The
// per-logon DBWIN transport carries ANSI bytes. Never claim an existing reader's
// objects. Check the producing PID before looking at any message bytes.
struct RouteReader {
    winrt::handle mapping, available, data;
    const char* view{};
    ~RouteReader() { if (view) UnmapViewOfFile(view); }
    bool start() {
        mapping.attach(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096,
                                           L"Local\\DBWIN_BUFFER"));
        if (!mapping || GetLastError() == ERROR_ALREADY_EXISTS) return false;
        available.attach(CreateEventW(nullptr, FALSE, FALSE, L"Local\\DBWIN_BUFFER_READY"));
        if (!available || GetLastError() == ERROR_ALREADY_EXISTS) return false;
        data.attach(CreateEventW(nullptr, FALSE, FALSE, L"Local\\DBWIN_DATA_READY"));
        if (!data || GetLastError() == ERROR_ALREADY_EXISTS) return false;
        view = static_cast<const char*>(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, 4096));
        return view && SetEvent(available.get());
    }
    bool consume(DWORD hostPid, SessionSnapshot& snapshot) {
        DWORD pid{};
        memcpy(&pid, view, sizeof pid);
        std::optional<std::pair<uint64_t, MediaPath>> event;
        if (pid == hostPid) {
            const auto msg = view + sizeof pid;
            size_t n = strnlen_s(msg, 4096 - sizeof pid);
            if (n < 4096 - sizeof pid) event = routeEvent({msg, n});
        }
        SetEvent(available.get());
        if (event) {
            if (auto i = snapshot.paths.find(event->first); i != snapshot.paths.end() && i->second != event->second) {
                i->second = event->second;
                return true;
            }
        }
        return false;
    }
};

void readUpdates(HANDLE pipe, HANDLE stop, uint64_t& sessionGroup, DesktopPeriods& periods,
                 const std::function<void(const HostView&)>& publish) {
    winrt::handle ready{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!ready) return;
    ULONG pid{};
    GetNamedPipeServerProcessId(pipe, &pid);
    SessionSnapshot snapshot;
    uint64_t period{};
    std::unique_ptr<RouteReader> reader;
    auto tryObserve = [&] {
        if (pid && !reader && snapshot.valid && !snapshot.paths.empty()) {
            auto candidate = std::make_unique<RouteReader>();
            if (candidate->start()) reader = std::move(candidate);
        }
        publish(summarize(snapshot, reader != nullptr, sessionGroup, period));
    };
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
            for (;;) {
                const HANDLE waits[]{stop, ready.get(), reader ? reader->data.get() : nullptr};
                const DWORD retry = !reader && pid && !snapshot.paths.empty() ? 5000 : INFINITE;
                auto signaled = WaitForMultipleObjects(reader ? 3 : 2, waits, FALSE, retry);
                if (signaled == WAIT_OBJECT_0 + 1) break;
                if (signaled == WAIT_OBJECT_0 + 2) {
                    if (reader->consume(pid, snapshot)) publish(summarize(snapshot, true, sessionGroup, period));
                } else if (signaled == WAIT_TIMEOUT) tryObserve();
                else {
                    CancelIoEx(pipe, &op);
                    GetOverlappedResult(pipe, &op, &bytes, TRUE);
                    return;
                }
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
            if (mergeSnapshot(snapshot, parseSnapshot(pending.substr(consumed, end - consumed)))) {
                ++sessionGroup;
                period = periods.observe(snapshot);
            }
            if (!snapshot.valid || snapshot.paths.empty()) reader.reset();
            tryObserve();
            consumed = end + 1;
        }
        pending.erase(0, consumed);
        if (pending.size() > maxLine) break;
    }
}
}

void watchHost(HANDLE stop, const std::function<void(const HostView&)>& publish) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        DWORD session{};
        if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) return;
        const auto name = std::wstring(L"\\\\.\\pipe\\airhand-host-") + std::to_wstring(session);
        std::optional<HostView> last;
        auto changed = [&](const HostView& view) {
            if (!last || *last != view) { last = view; publish(view); }
        };
        DWORD retry = 1000;
        uint64_t sessionGroup = 0; // Also advances on the first snapshot after a pipe reconnect.
        DesktopPeriods periods;
        while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
            // The service pushes the initial snapshot and later changes. No command is sent.
            const HANDLE raw = CreateFileW(name.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
            if (raw != INVALID_HANDLE_VALUE) {
                winrt::handle pipe{raw};
                if (officialOwner(pipe.get())) {
                    retry = 1000;
                    readUpdates(pipe.get(), stop, sessionGroup, periods, changed);
                }
            }
            changed({});
            if (WaitForSingleObject(stop, retry) != WAIT_TIMEOUT) break;
            retry = (std::min)(retry * 2, 8000UL);
        }
        winrt::uninit_apartment();
    } catch (const winrt::hresult_error&) {
        publish({});
    }
}
