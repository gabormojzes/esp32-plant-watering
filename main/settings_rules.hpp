#pragma once

#include <concepts>
#include <cstdint>

#include "hardware/adc_range.hpp"
#include "sensor_calibration.hpp"
#include "shared/constants.hpp"
#include "shared/math_utils.hpp"

// What a runtime setting may hold. Each rule is written as what it admits, which
// leaves NaN out.
namespace settings_rules {

// No upper bound of its own. The widest deadband depends on the target, since the
// band must fit the percent range.
inline constexpr float MIN_MOISTURE_DEADBAND{0.0f};
inline constexpr std::int64_t MIN_IRRIGATION_RUN_LENGTH_US{1};  // Any positive run length
inline constexpr std::int64_t MAX_IRRIGATION_RUN_LENGTH_US{300 * constants::US_PER_S};
inline constexpr std::int64_t MIN_IRRIGATION_WAIT_TIME_US{0};  // Back-to-back runs allowed
inline constexpr std::int64_t MAX_IRRIGATION_WAIT_TIME_US{86400 * constants::US_PER_S};

template <std::floating_point T>
constexpr bool is_valid_percent(T value) {
    return math_utils::is_in_percent_range(value) && math_utils::nearest_tenth(value) == value;
}

constexpr bool is_valid_moisture_band(float moisture_target, float moisture_deadband) {
    return moisture_deadband >= MIN_MOISTURE_DEADBAND &&
           math_utils::is_in_percent_range(moisture_target - moisture_deadband) &&
           math_utils::is_in_percent_range(moisture_target + moisture_deadband);
}

constexpr bool is_valid_sensor_calibration(const SensorCalibration& sensor_calibration) {
    return sensor_calibration.adc_min < sensor_calibration.adc_max &&
           sensor_calibration.adc_max <= adc_range::MAX_RAW;
}

constexpr bool is_valid_irrigation_run_length(std::int64_t irrigation_run_length_us) {
    return irrigation_run_length_us >= MIN_IRRIGATION_RUN_LENGTH_US &&
           irrigation_run_length_us <= MAX_IRRIGATION_RUN_LENGTH_US;
}

constexpr bool is_valid_irrigation_wait_time(std::int64_t irrigation_wait_time_us) {
    return irrigation_wait_time_us >= MIN_IRRIGATION_WAIT_TIME_US &&
           irrigation_wait_time_us <= MAX_IRRIGATION_WAIT_TIME_US;
}

}  // namespace settings_rules
