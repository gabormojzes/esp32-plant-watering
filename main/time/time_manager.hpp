#pragma once

#include <cstdint>
#include <optional>

#include "shared/time_zone_utils.hpp"
#include "time/time_info.hpp"
#include "time/time_source.hpp"

// The device time and its zone. The time is not set at start, and a set
// carries over to the system clock, which keeps it running.
class TimeManager {
public:
    struct Config {
        // The zone's IANA name
        const char* zone;
        time_zone_utils::TimeZoneRule rule;
    };

    explicit TimeManager(const Config& config);
    // Sets the time from whole seconds since 1970-01-01 00:00:00 local time. A time
    // the clock skips changes nothing, and nor does one outside
    // time_utils::MIN_TIME_S..MAX_TIME_S in local time or in UTC. A time the clock
    // passes twice takes the earlier instant.
    void set_local(std::int64_t local_s);
    bool accepts_local(std::int64_t local_s) const;
    std::optional<std::int64_t> local_time_of_day() const;
    TimeInfo info() const;

private:
    std::optional<std::int64_t> utc_from_local(std::int64_t local_s) const;
    void set_utc(std::int64_t utc_s, TimeSource source);

    Config config_{};
    TimeSource source_{TimeSource::None};
};
