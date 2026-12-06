#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "shared/time_zone_utils.hpp"
#include "time/time_info.hpp"
#include "time/time_provider.hpp"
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

    TimeManager(const Config& config, std::span<TimeProvider* const> time_providers);
    void start();
    void resync();
    // Sets the time from each provider's newest sample, carried forward to `now_us`.
    // A sample stamped later than `now_us` changes nothing, since the clock it was
    // stamped on has stepped back.
    void tick(std::int64_t now_us);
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
    void set_utc(std::int64_t utc_us, TimeSource source);

    Config config_{};
    std::span<TimeProvider* const> time_providers_;
    TimeSource source_{TimeSource::None};
};
