#include "update.h"
#include "update_transport.h"
#include "traffic.h"
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <limits>
#include <vector>

namespace updates {
namespace {
struct Http {
    HINTERNET h;
    explicit Http(HINTERNET handle) : h(handle) {}
    ~Http() { if (h) WinHttpCloseHandle(h); }
    Http(const Http&) = delete;
    Http& operator=(const Http&) = delete;
};
constexpr std::wstring_view github = L"github.com";
constexpr size_t maxPackage = 32 * 1024 * 1024;
bool redirect(DWORD code) { return code == 301 || code == 302 || code == 303 || code == 307 || code == 308; }
bool allowedHost(std::wstring_view host) {
    return host == github || host == L"release-assets.githubusercontent.com" ||
           host == L"objects.githubusercontent.com";
}
std::wstring header(HINTERNET request, DWORD which) {
    DWORD bytes{};
    WinHttpQueryHeaders(request, which, nullptr, nullptr, &bytes, nullptr);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || !bytes || bytes > 32768) return {};
    std::wstring result(bytes / sizeof(wchar_t), 0);
    if (!WinHttpQueryHeaders(request, which, nullptr, result.data(), &bytes, nullptr)) return {};
    result.resize(bytes / sizeof(wchar_t));
    return result;
}
// Redirects are followed explicitly so a response cannot move a package to HTTP,
// a different port, an unrelated host, or a URL carrying credentials.
}
std::optional<transport::Reply> transport::fetch(std::wstring url, Access access, size_t limit, bool latestRedirect,
                           const std::atomic_bool& cancel) {
    const auto agent = L"AirHandFrameKeeper/" + std::wstring(version);
    Http session(WinHttpOpen(agent.c_str(),
        access == Access::Direct ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.h || !WinHttpSetTimeouts(session.h, 5000, 7000, 7000, 8000)) return {};
    DWORD one = 1;
    WinHttpSetOption(session.h, WINHTTP_OPTION_CONNECT_RETRIES, &one, sizeof one);
    const auto deadline = GetTickCount64() + 90000;
    for (int hop = 0; hop <= 5 && !cancel && GetTickCount64() < deadline; ++hop) {
        URL_COMPONENTS parts{sizeof parts};
        parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = (DWORD)-1;
        parts.dwUserNameLength = parts.dwPasswordLength = (DWORD)-1;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS ||
            parts.nPort != 443 || parts.dwUserNameLength || parts.dwPasswordLength) return {};
        std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        if (!allowedHost(host)) return {};
        std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
        Http connection(WinHttpConnect(session.h, host.c_str(), 443, 0));
        if (!connection.h) return {};
        Http request(WinHttpOpenRequest(connection.h, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if (!request.h || !WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never) ||
            !WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
            cancel || !WinHttpReceiveResponse(request.h, nullptr)) return {};
        DWORD code{}, n = sizeof code;
        if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &code, &n, nullptr)) return {};
        if (redirect(code)) {
            auto dest = header(request.h, WINHTTP_QUERY_LOCATION);
            if (dest.empty()) return {};
            if (dest.front() == L'/') {
                if (dest.starts_with(L"//")) return {};
                dest = L"https://" + host + dest;
            }
            if (latestRedirect) return Reply{dest, {}};
            url = std::move(dest);
            continue;
        }
        if (code != 200 || latestRedirect) return {};
        Reply result;
        char buf[16384];
        DWORD bytes{};
        while (!cancel && GetTickCount64() < deadline && WinHttpReadData(request.h, buf, sizeof buf, &bytes)) {
            if (!bytes) return result;
            if (bytes > limit - result.bytes.size()) break;
            result.bytes.append(buf, bytes);
        }
        return {};
    }
    return {};
}
namespace {
std::optional<std::string> expectedHash(const std::string& manifest, const std::string& name) {
    std::optional<std::string> found;
    std::string_view remaining(manifest);
    while (!remaining.empty()) {
        auto newline = remaining.find('\n');
        auto line = remaining.substr(0, newline);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.size() == 66 + name.size() && line.substr(64,2) == "  " && line.substr(66) == name) {
            if (found) return {};
            std::string digest(line.substr(0, 64));
            for (auto& ch : digest) if (ch >= 'A' && ch <= 'F') ch += 'a' - 'A';
            if (digest.find_first_not_of("0123456789abcdef") != digest.npos) return {};
            found = std::move(digest);
        }
        if (newline == remaining.npos) break;
        remaining.remove_prefix(newline + 1);
    }
    return found;
}
}

std::optional<Version> parseTag(std::wstring_view s) {
    if (!s.starts_with(L'v')) return {};
    s.remove_prefix(1);
    Version result{};
    for (size_t i = 0; i < result.size(); ++i) {
        auto dot = s.find(L'.');
        auto part = s.substr(0, dot);
        if (part.empty() || part.size() > 6 || (part.size() > 1 && part.front() == L'0')) return {};
        for (auto c : part) {
            if (c < L'0' || c > L'9') return {};
            result[i] = result[i] * 10 + static_cast<unsigned>(c - L'0');
        }
        if (i + 1 == result.size()) return dot == s.npos ? std::optional(result) : std::nullopt;
        if (dot == s.npos) return {};
        s.remove_prefix(dot + 1);
    }
    return {};
}
std::optional<Release> transport::latestWith(const std::atomic_bool& cancel, Fetch& get) {
    const auto prefix = std::wstring(releases) + L"/tag/";
    for (auto via : {Access::Direct, Access::WindowsProxy}) {
        if (cancel) break;
        auto response = get(std::wstring(releases) + L"/latest", via, 0, true, cancel);
        if (!response || !response->location.starts_with(prefix)) continue;
        auto tag = response->location.substr(prefix.size());
        auto parsed = parseTag(tag);
        if (parsed) {
            std::wstring current = L"v" + std::wstring(version);
            auto suffix = current.find(L'-');
            auto base = parseTag(current.substr(0, suffix));
            if (!base) return {};
            return Release{tag, *parsed > *base || (*parsed == *base && suffix != current.npos), via};
        }
    }
    return {};
}
std::optional<std::string> transport::downloadWith(std::wstring_view tag, bool portable,
                                    const std::atomic_bool& cancel, Access& via, Fetch& get) {
    if (!parseTag(tag)) return {};
    const auto base = std::wstring(releases) + L"/download/" + std::wstring(tag) + L"/";
    std::wstring filename = portable ? L"AirHandFrameKeeper.exe" :
        L"AirHandFrameKeeper-" + std::wstring(tag.substr(1)) + L"-windows-x64-setup.exe";
    std::string name;
    for (wchar_t c : filename) name += static_cast<char>(c); // Filename contains only ASCII and a parsed version.
    for (auto method : {Access::Direct, Access::WindowsProxy}) {
        if (cancel) break;
        auto sums = get(base + L"SHA256SUMS.txt", method, 32768, false, cancel);
        if (!sums) continue;
        auto hash = expectedHash(sums->bytes, name);
        if (!hash) continue;
        auto second = method == Access::Direct ? Access::WindowsProxy : Access::Direct;
        for (auto route : {method, second}) {
            if (cancel) break;
            auto package = get(base + filename, route, maxPackage, false, cancel);
            if (package && package->bytes.starts_with("MZ") && sha256(package->bytes) == *hash) {
                via = route;
                return std::move(package->bytes);
            }
        }
    }
    return {};
}
std::optional<Release> latest(const std::atomic_bool& cancel) {
    return transport::latestWith(cancel, transport::fetch);
}
std::optional<std::string> download(std::wstring_view tag, bool portable,
                                    const std::atomic_bool& cancel, Access& via) {
    return transport::downloadWith(tag, portable, cancel, via, transport::fetch);
}
}
