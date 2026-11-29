#pragma once

#include <cstdint>
#include <optional>

// The hours of the local clock, every day, in which automatic irrigation holds off
struct QuietWindow {
    bool enabled;
    std::int64_t start_s;  // From midnight, inclusive
    std::int64_t end_s;    // From midnight, exclusive

    bool operator==(const QuietWindow&) const = default;

    // Whether `time_of_day_s` falls inside, whether the window is enabled or not
    constexpr bool contains(std::int64_t time_of_day_s) const {
        if (start_s < end_s) {
            return time_of_day_s >= start_s && time_of_day_s < end_s;
        }
        return time_of_day_s >= start_s || time_of_day_s < end_s;
    }

    // Whether automatic irrigation holds off at `time_of_day_s`, which is nullopt
    // while the device time is not set
    constexpr bool active_at(std::optional<std::int64_t> time_of_day_s) const {
        return enabled && time_of_day_s && contains(*time_of_day_s);
    }
};
