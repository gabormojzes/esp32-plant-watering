#pragma once

#include <cstdint>
#include <optional>

#include "time/time_source.hpp"

struct TimeSample {
    // Microseconds since the epoch, UTC
    std::int64_t utc_us{0};
    // When the time arrived, on the monotonic clock TimeManager::tick counts in
    std::int64_t received_us{0};
};

// A source of the time that delivers it in the background
class TimeProvider {
public:
    virtual ~TimeProvider() = default;
    virtual void start() = 0;
    // Asks for the time again at once
    virtual void resync() = 0;
    // Takes the newest sample not yet taken. Never blocks.
    [[nodiscard]] virtual std::optional<TimeSample> poll() = 0;
    virtual TimeSource source() const = 0;
};
