#pragma once

#include <cstdint>

// Stands in for the system clock, since a host test cannot set the computer's own
namespace fake_system_time {

// What system_time::now returns and system_time::set writes, in microseconds
inline std::int64_t now_us{0};

}  // namespace fake_system_time
