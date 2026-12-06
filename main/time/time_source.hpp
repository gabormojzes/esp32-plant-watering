#pragma once

#include <cstdint>

enum class TimeSource : std::uint8_t {
    None,
    Manual,
    Sntp,
};

constexpr const char* source_name(TimeSource source) {
    switch (source) {
        case TimeSource::None:
            return "none";
        case TimeSource::Manual:
            return "manual";
        case TimeSource::Sntp:
            break;
    }
    return "sntp";
}
