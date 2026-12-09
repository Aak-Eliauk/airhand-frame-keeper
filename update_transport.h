#pragma once
#include "update.h"

namespace updates::transport {
struct Reply { std::wstring location; std::string bytes; };
using Fetch = std::optional<Reply>(std::wstring url, Access access, size_t limit,
                                   bool redirectOnly, const std::atomic_bool& cancel);
Fetch fetch;
std::optional<Release> latestWith(const std::atomic_bool& cancel, Fetch& get);
std::optional<std::string> downloadWith(std::wstring_view tag, bool portable,
    const std::atomic_bool& cancel, Access& via, Fetch& get);
}
