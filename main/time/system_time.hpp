#pragma once

#include <cstdint>

// The system clock, which keeps running from where it was set. Both functions
// count microseconds from the epoch, UTC.
namespace system_time {

void set(std::int64_t utc_us);
std::int64_t now();

}  // namespace system_time
