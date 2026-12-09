#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

enum class MediaPath { Unknown, Direct, Relay };
enum class Server { Unknown, UpstreamDefault, Other };
enum class Traffic { Idle, Full, LimitedUnknown, LimitedRelay, BlockedRelay };
struct HostView {
    int desktops{-1}, direct{}, relay{};
    Server server{};
    bool observing{};
    bool operator==(const HostView&) const = default;
};
struct SessionSnapshot {
    bool valid{};
    Server server{};
    std::string identity;
    std::map<uint64_t, MediaPath> paths;
};
SessionSnapshot parseSnapshot(const std::string& line);
std::optional<std::pair<uint64_t, MediaPath>> routeEvent(std::string_view message);
void mergeSnapshot(SessionSnapshot& current, SessionSnapshot next);
HostView summarize(const SessionSnapshot& snapshot, bool observing);
Traffic trafficPolicy(const HostView& view, bool manual, bool paused);
std::string sha256(std::string_view data);
