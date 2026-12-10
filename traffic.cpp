#include "traffic.h"
#include <windows.h>
#include <bcrypt.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <charconv>

std::string sha256(std::string_view data) {
    if (data.size() > ULONG_MAX) return {};
    unsigned char digest[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())), static_cast<ULONG>(data.size()),
        digest, sizeof digest) != 0) return {};
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (auto b : digest) { out += digits[b >> 4]; out += digits[b & 15]; }
    return out;
}

namespace {
std::string normalized(winrt::hstring const& value) {
    auto s = winrt::to_string(value);
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == s.npos) return {};
    s = s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}
// Windows.Data.Json exposes numbers as doubles. Preserve Rust u64 integer tokens
// before parsing, without inspecting quoted JSON strings (including escaped quotes).
std::string exactIntegers(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        auto start = i;
        const char c = s[i++];
        if (c == '"') {
            while (i < s.size()) {
                const char ch = s[i++];
                if (ch == '\\' && i < s.size()) ++i;
                else if (ch == '"') break;
            }
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            while (i < s.size() && std::string_view("0123456789.eE+-").find(s[i]) != s.npos) ++i;
            auto value = s.substr(start, i - start);
            if (value.find_first_not_of("0123456789") == value.npos) {
                out += '"'; out += value; out += '"'; continue;
            }
        }
        out += s.substr(start, i - start);
    }
    return out;
}
bool decimalId(std::string_view s, uint64_t& id) {
    if (s.empty()) return false;
    auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), id);
    return error == std::errc{} && end == s.data() + s.size();
}
}

SessionSnapshot parseSnapshot(const std::string& json) {
    using namespace winrt::Windows::Data::Json;
    SessionSnapshot result;
    try {
        auto root = JsonObject::Parse(winrt::to_hstring(exactIntegers(json)));
        for (auto const& value : root.GetNamedObject(L"host").GetNamedArray(L"controllers")) {
            auto controller = value.GetObject();
            if (controller.GetNamedBoolean(L"terminal")) continue;
            uint64_t id{};
            if (!decimalId(winrt::to_string(controller.GetNamedString(L"session_id")), id) ||
                !result.paths.emplace(id, MediaPath::Unknown).second) return {};
        }
        if (root.HasKey(L"server") && root.GetNamedValue(L"server").ValueType() == JsonValueType::Object) {
            const auto choice = root.GetNamedObject(L"server");
            const auto endpoint = normalized(choice.GetNamedString(L"server", L""));
            const auto pin = normalized(choice.GetNamedString(L"fingerprint", L""));
            if (!endpoint.empty()) {
                result.identity = sha256(endpoint + "|" + pin);
                if (endpoint == "39.105.40.56:4433")
                    result.server = Server::UpstreamDefault;
                else if (!result.identity.empty()) result.server = Server::Other;
            }
        }
        result.valid = true;
    } catch (const winrt::hresult_error&) { return {}; }
    return result;
}

std::optional<std::pair<uint64_t, MediaPath>> routeEvent(std::string_view log) {
    constexpr std::string_view prefix = "Airhand: ";
    if (!log.starts_with(prefix)) return {};
    log.remove_prefix(prefix.size());
    while (log.starts_with(' ')) log.remove_prefix(1);
    constexpr std::string_view module = "INFO airhand_link::direct::host: ";
    if (!log.starts_with(module)) return {};
    log.remove_prefix(module.size());
    auto eol = log.find_first_of("\r\n");
    log = log.substr(0, eol);
    constexpr std::string_view idKey = " session_id=";
    auto fields = log.rfind(idKey);
    if (fields == log.npos) return {};
    auto message = log.substr(0, fields);
    log.remove_prefix(fields + idKey.size());
    uint64_t id{};
    auto end = log.find(' ');
    if (!decimalId(log.substr(0, end), id)) return {};
    MediaPath path = MediaPath::Unknown;
    if (message == "video and audio switch paths") {
        if (end == log.npos) return {};
        auto dest = log.substr(end + 1);
        dest = dest.substr(0, dest.find(' '));
        if (dest == "to=Direct") path = MediaPath::Direct;
        else if (dest == "to=Relay") path = MediaPath::Relay;
        else return {};
    } else if (message.starts_with("direct path closed: ") ||
               message == "no direct path (symmetric NAT or a firewall?), staying on the relay") {
        path = MediaPath::Relay;
    } else if (message != "direct path established") return {};
    return std::pair{id, path};
}

bool mergeSnapshot(SessionSnapshot& current, SessionSnapshot next) {
    const bool sameServer = current.valid && next.valid && current.identity == next.identity;
    bool sameGroup = sameServer && current.paths.size() == next.paths.size();
    if (sameServer) {
        for (auto& [id, route] : next.paths) {
            if (auto old = current.paths.find(id); old != current.paths.end()) route = old->second;
            else sameGroup = false;
        }
    }
    current = std::move(next);
    return !sameGroup;
}
uint64_t DesktopPeriods::observe(const SessionSnapshot& next) {
    if (!next.valid) return 0;
    if (next.paths.empty()) {
        controllers.clear();
        return 0;
    }
    if (server != next.identity || std::none_of(controllers.begin(), controllers.end(),
            [&](uint64_t id) { return next.paths.contains(id); })) {
        ++sequence;
    }
    server = next.identity;
    controllers.clear();
    for (const auto& entry : next.paths) controllers.push_back(entry.first);
    return sequence;
}
HostView summarize(const SessionSnapshot& snapshot, bool observing, uint64_t sessionGroup, uint64_t desktopPeriod) {
    if (!snapshot.valid) return {};
    HostView v{static_cast<int>(snapshot.paths.size()), 0, 0, snapshot.server, observing,
               snapshot.paths.empty() ? 0 : sessionGroup, snapshot.paths.empty() ? 0 : desktopPeriod};
    if (observing) for (const auto& entry : snapshot.paths) {
        v.direct += entry.second == MediaPath::Direct;
        v.relay += entry.second == MediaPath::Relay;
    }
    return v;
}
Traffic trafficPolicy(const HostView& v, bool manual, bool paused, uint64_t lowTrafficGroup) {
    if (paused || (!manual && v.desktops <= 0)) return Traffic::Idle;
    if (v.desktops == 0 || (v.desktops > 0 && v.direct == v.desktops)) return Traffic::Full;
    if (v.relay > 0) {
        if (v.server == Server::UpstreamDefault) return Traffic::PublicRelay;
        if (lowTrafficGroup && lowTrafficGroup == v.sessionGroup) return Traffic::LimitedRelay;
        return Traffic::OtherRelay;
    }
    return Traffic::UnknownPath;
}
MarkerSettings effectiveMarker(Traffic policy, int size, int fps) {
    if (policy == Traffic::Idle) return {};
    if (policy == Traffic::PublicRelay || policy == Traffic::LimitedRelay) return {1, (std::min)(fps, 15)};
    return {size, fps};
}
