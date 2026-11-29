#pragma once

#include <cstdint>
#include <optional>

struct TimeInfo {
    const char* source{""};
    std::optional<std::int64_t> utc_s;
    std::optional<std::int64_t> local_s;
    const char* zone{""};
};
