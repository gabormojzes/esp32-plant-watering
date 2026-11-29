#include "fake_system_time.hpp"

#include <cstdint>

#include "time/system_time.hpp"

void system_time::set(std::int64_t utc_us) {
    fake_system_time::now_us = utc_us;
}

std::int64_t system_time::now() {
    return fake_system_time::now_us;
}
