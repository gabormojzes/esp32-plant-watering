#include "time/system_time.hpp"

#include <sys/time.h>

#include "shared/constants.hpp"
#include "shared/time_utils.hpp"

void system_time::set(std::int64_t utc_us) {
    const std::int64_t seconds{time_utils::to_seconds_floor(utc_us)};
    const timeval value{
        .tv_sec = seconds,
        .tv_usec = static_cast<suseconds_t>(utc_us - (seconds * constants::US_PER_S)),
    };
    settimeofday(&value, nullptr);
}

std::int64_t system_time::now() {
    timeval value{};
    gettimeofday(&value, nullptr);
    return (static_cast<std::int64_t>(value.tv_sec) * constants::US_PER_S) + value.tv_usec;
}
