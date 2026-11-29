#pragma once

#include <cstdint>

enum class TimeSource : std::uint8_t {
    None,
    Manual,
};

constexpr const char* source_name(TimeSource source) {
    switch (source) {
        case TimeSource::None:
            return "none";
        case TimeSource::Manual:
            break;
    }
    return "manual";
}
