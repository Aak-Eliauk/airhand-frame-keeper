#include "../traffic.h"
#include "../update_transport.h"
#include <winrt/base.h>
#include <iostream>
#include <stdexcept>

void require(bool ok, const char* reason) { if (!ok) throw std::runtime_error(reason); }
using namespace updates;
using transport::Reply;
namespace {
enum class Fixture { SplitRoutes, CorruptBoth, DuplicateDigest, UntrustedLocation };
Fixture fixture{};
int directGets{}, proxyGets{};
const std::string installer = "MZfixture package", file = "AirHandFrameKeeper-12.3.4-windows-x64-setup.exe";
std::optional<Reply> fixtureGet(std::wstring url, Access a, size_t, bool redirectOnly, const std::atomic_bool&) {
    (a == Access::Direct ? directGets : proxyGets)++;
    if (redirectOnly) {
        if (a == Access::Direct) return {};
        if (fixture == Fixture::UntrustedLocation) return Reply{L"https://example.org/tag/v12.3.4", {}};
        return Reply{std::wstring(releases) + L"/tag/v12.3.4", {}};
    }
    if (url.ends_with(L"/SHA256SUMS.txt")) {
        if (a == Access::WindowsProxy) return {};
        auto line = sha256(installer) + "  " + file + "\r\n";
        return Reply{{}, fixture == Fixture::DuplicateDigest ? line + line : line};
    }
    return Reply{{}, (a == Access::Direct || fixture == Fixture::CorruptBoth) ? "MZdamaged" : installer};
}
void routes() {
    constexpr uint64_t big = UINT64_MAX;
    const std::string input = R"({"host":{"controllers":[{"session_id":18446744073709551615,"terminal":false,"peer":"\""},{"session_id":18446744073709551614,"terminal":false},{"session_id":1,"terminal":true}]},"server":{"server":"example.invalid:88","fingerprint":""}})";
    auto snapshot = parseSnapshot(input);
    require(snapshot.valid && snapshot.paths.size() == 2 && snapshot.paths.contains(big) &&
            snapshot.paths.contains(big-1) && snapshot.server == Server::Other, "distinct 64-bit IDs or terminal filter");
    auto parse = [](std::string msg) { return routeEvent("Airhand:  INFO airhand_link::direct::host: " + msg); };
    auto direct = parse("video and audio switch paths session_id=18446744073709551615 to=Direct lost=false");
    require(direct && direct->first == big && direct->second == MediaPath::Direct, "media selected direct");
    require(parse("video and audio switch paths session_id=1 to=Relay lost=true")->second == MediaPath::Relay, "relay transition");
    require(parse("direct path closed: idle timeout session_id=1")->second == MediaPath::Relay, "relay after close");
    require(parse("no direct path (symmetric NAT or a firewall?), staying on the relay session_id=1")->second == MediaPath::Relay, "relay after retry");
    require(parse("direct path established session_id=1 peer=omitted")->second == MediaPath::Unknown, "transport alone is ambiguous");
    require(!parse("video and audio switch paths session_id=18446744073709551616 to=Direct") &&
            !routeEvent("other: INFO airhand_link::direct::host: video and audio switch paths session_id=1 to=Direct"),
            "reject unrelated events and overflow");
    snapshot.paths[big] = MediaPath::Direct;
    require(!mergeSnapshot(snapshot, parseSnapshot(input)), "ordinary status update keeps session group");
    require(summarize(snapshot, true).direct == 1 && !summarize(snapshot, false).direct, "observer loss");
    auto changed = parseSnapshot(input); changed.identity = "new server";
    require(mergeSnapshot(snapshot, changed), "server switch starts new group");
    require(summarize(snapshot,true).direct == 0, "server switch clears old routes");
    snapshot.paths[big] = MediaPath::Direct;
    changed.paths.erase(big); changed.paths.emplace(8, MediaPath::Unknown);
    require(mergeSnapshot(snapshot, changed), "replacement at same count starts new group");
    require(summarize(snapshot,true).direct == 0, "controller replaced at same count");
    require(!parseSnapshot("{").valid, "malformed snapshot");
    require(trafficPolicy({}, false, false) == Traffic::Idle && trafficPolicy({}, true, false) == Traffic::UnknownPath, "missing status");
    require(trafficPolicy({0}, true, false) == Traffic::Full && trafficPolicy({0}, false, false) == Traffic::Idle, "local vs automatic standby");
    require(trafficPolicy({2,2,0,Server::UpstreamDefault}, false, false) == Traffic::Full, "direct via default signaling");
    require(trafficPolicy({2,1,0,Server::UpstreamDefault}, false, false) == Traffic::UnknownPath, "unresolved second controller");
    auto serverAt = [&](std::string address) {
        auto sample = input;
        sample.replace(sample.find("example.invalid:88"), sizeof("example.invalid:88")-1, address);
        return parseSnapshot(sample).server;
    };
    require(serverAt("39.105.40.56:4433") == Server::UpstreamDefault &&
            serverAt("39.105.40.56:4434") == Server::Other &&
            serverAt("39.105.40.57:4433") == Server::Other, "exact official relay endpoint");
    const HostView publicRelay{2,1,1,Server::UpstreamDefault,true,41};
    const HostView otherRelay{1,0,1,Server::Other,true,41};
    require(trafficPolicy(publicRelay, true, false, 41) == Traffic::PublicRelay, "public cap holds even with matching override");
    require(trafficPolicy({1,0,1,Server::Unknown}, false, false) == Traffic::OtherRelay, "unidentified relay keeps selected rate");
    require(trafficPolicy(otherRelay, true, false) == Traffic::OtherRelay, "other relay initially unrestricted");
    require(trafficPolicy(otherRelay, false, false, 41) == Traffic::LimitedRelay, "manual low rate for this connection");
    require(trafficPolicy(otherRelay, false, false, 40) == Traffic::OtherRelay, "manual low rate expires on reconnect");
    require(trafficPolicy({1,0,0,Server::UpstreamDefault,true,41}, false, false, 41) == Traffic::UnknownPath, "unknown media keeps selected rate even at official endpoint");
    require(trafficPolicy(otherRelay, false, true, 41) == Traffic::Idle, "explicit pause while restored");
    auto disconnected = parseSnapshot(R"({"host":{"controllers":[]}})");
    require(mergeSnapshot(snapshot, disconnected) && summarize(snapshot, false, 41).sessionGroup == 0, "disconnect invalidates override");
    require(mergeSnapshot(snapshot, parseSnapshot(input)) && summarize(snapshot, true, 42).sessionGroup == 42, "reconnect starts fresh");
    for (auto limited : {Traffic::LimitedRelay, Traffic::PublicRelay}) {
        const auto marker = effectiveMarker(limited, 16, 120);
        require(marker.size == 1 && marker.fps == 15, "keep drawing at 15 FPS on relay");
    }
    for (auto unrestricted : {Traffic::Full, Traffic::UnknownPath, Traffic::OtherRelay}) {
        const auto marker = effectiveMarker(unrestricted, 8, 60);
        require(marker.size == 8 && marker.fps == 60, "restore saved size and FPS together");
    }
    require(effectiveMarker(Traffic::Idle, 1, 60).fps == 0, "idle draw plan");
    require(trafficPolicy({1,1}, true, true) == Traffic::Idle, "explicit pause");
}
void desktopPeriods() {
    DesktopPeriods periods;
    SessionSnapshot s{true, Server::Other, "test-server", {{7, MediaPath::Unknown}}};
    const auto first = periods.observe(s);
    require(first != 0 && periods.observe(s) == first, "first desktop period");
    s.paths[9] = MediaPath::Direct;
    require(periods.observe(s) == first, "second simultaneous controller");
    s.paths.erase(7);
    require(periods.observe(s) == first, "one controller remains");
    require(periods.observe({}) == 0 && periods.observe(s) == first, "pipe loss during the same connection");
    s.paths = {{11, MediaPath::Unknown}};
    const auto second = periods.observe(s);
    require(second != first, "replacement connection without an observed empty snapshot");
    s.paths.clear();
    require(periods.observe(s) == 0, "last controller disconnected");
    s.paths[11] = MediaPath::Relay;
    const auto third = periods.observe(s);
    require(third != second, "subsequent connection reused the same session id");
    s.identity = "different-server";
    require(periods.observe(s) != third, "server changed with the same session id");
}
void updater() {
    require(parseTag(L"v0.10.0") > parseTag(L"v0.2.12") && !parseTag(L"v0.2.0/../bad") &&
            !parseTag(L"v0.2") && !parseTag(L"v0.02.0") && !parseTag(L"v1.0.0-beta"), "release version");
    require(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "hash vector");
    std::atomic_bool cancel{};
    auto r = transport::latestWith(cancel, fixtureGet);
    require(r && r->tag == L"v12.3.4" && r->newer && r->via == Access::WindowsProxy && directGets == 1 && proxyGets == 1, "metadata fallback");
    Access via{};
    auto pkg = transport::downloadWith(r->tag, false, cancel, via, fixtureGet);
    require(pkg && *pkg == installer && via == Access::WindowsProxy, "split routes / retry corrupted body");
    for (auto fails : {Fixture::CorruptBoth, Fixture::DuplicateDigest}) {
        fixture = fails;
        require(!transport::downloadWith(r->tag, false, cancel, via, fixtureGet), "reject invalid package");
    }
    fixture = Fixture::UntrustedLocation;
    require(!transport::latestWith(cancel, fixtureGet), "redirect origin");
    cancel = true;
    auto before = directGets + proxyGets;
    require(!transport::latestWith(cancel, fixtureGet) && !transport::downloadWith(r->tag, false, cancel, via, fixtureGet) &&
            before == directGets + proxyGets, "cancel before network access");
}
int network() {
    std::atomic_bool cancel{};
    auto r = latest(cancel);
    if (!r) { std::cerr << "GitHub latest unavailable\n"; return 2; }
    std::wcout << L"GitHub stable " << r->tag << L" newer=" << r->newer << std::endl;
    for (auto route : {Access::Direct, Access::WindowsProxy}) {
        auto check = transport::fetch(std::wstring(releases) + L"/latest", route, 0, true, cancel);
        std::cout << (route == Access::Direct ? "Direct" : "Windows proxy policy") <<
            " release redirect: " << (check && check->location == std::wstring(releases) + L"/tag/" + r->tag) << std::endl;
    }
    for (auto portable : {false, true}) {
        Access via{}; auto bytes = download(r->tag, portable, cancel, via);
        if (!bytes) { std::cerr << "Asset verification failed\n"; return 3; }
        std::cout << (portable ? "Portable" : "Setup") << " SHA256=" << sha256(*bytes) <<
            " via " << (via == Access::Direct ? "direct" : "Windows proxy policy") << std::endl;
    }
    return 0;
}
}
int main(int argc, char** argv) {
    try {
        winrt::init_apartment();
        routes(); desktopPeriods(); updater();
        std::cout << "Route, policy, integrity and fallback regressions passed.\n";
        return argc == 2 && std::string_view(argv[1]) == "--network" ? network() : 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
