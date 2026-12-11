#pragma once
#include <array>
#include <atomic>
#include <optional>
#include <string>

namespace updates {
inline constexpr wchar_t version[] = L"0.5.0-preview.4";
inline constexpr wchar_t releases[] = L"https://github.com/Aak-Eliauk/airhand-frame-keeper/releases";
enum class Access { Direct, WindowsProxy };
using Version = std::array<unsigned, 3>;
std::optional<Version> parseTag(std::wstring_view tag);
struct Release {
    std::wstring tag;
    bool newer{};
    Access via{};
};
std::optional<Release> latest(const std::atomic_bool& cancel);
std::optional<std::string> download(std::wstring_view tag, bool portable,
                                    const std::atomic_bool& cancel, Access& via);
}
