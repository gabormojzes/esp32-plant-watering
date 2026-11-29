#pragma once

#include <cstdint>

#include "quiet_window.hpp"
#include "sensor_calibration.hpp"
#include "settings_rules.hpp"

// The values a running device can change, seeded from boot defaults.
// Setters refuse an invalid value and return false, keeping every stored value
// valid. Not thread-safe; every value belongs to the single task that sets and
// reads it.
class RuntimeSettings {
public:
    struct Config {
        float moisture_target;
        float moisture_deadband;
        SensorCalibration sensor_calibration;
        std::int64_t irrigation_run_length_us;
        std::int64_t irrigation_wait_time_us;
        bool automatic_irrigation;
        QuietWindow quiet_window;

        bool operator==(const Config&) const = default;
    };

    explicit RuntimeSettings(const Config& config)
        : moisture_target_{config.moisture_target},
          moisture_deadband_{config.moisture_deadband},
          sensor_calibration_{config.sensor_calibration},
          irrigation_run_length_us_{config.irrigation_run_length_us},
          irrigation_wait_time_us_{config.irrigation_wait_time_us},
          automatic_irrigation_{config.automatic_irrigation},
          quiet_window_{config.quiet_window} {}

    // Target and deadband bound each other and are set as one, because a pair
    // that is valid together can be refused when its halves land one at a time.
    [[nodiscard]] bool set_moisture_band(float moisture_target, float moisture_deadband) {
        if (!settings_rules::is_valid_moisture_band(moisture_target, moisture_deadband)) {
            return false;
        }
        moisture_target_ = moisture_target;
        moisture_deadband_ = moisture_deadband;
        return true;
    }

    // The two ends bound each other and are set as one, for the same reason as
    // the band.
    [[nodiscard]] bool set_sensor_calibration(const SensorCalibration& sensor_calibration) {
        if (!settings_rules::is_valid_sensor_calibration(sensor_calibration)) {
            return false;
        }
        sensor_calibration_ = sensor_calibration;
        return true;
    }

    [[nodiscard]] bool set_irrigation_run_length(std::int64_t irrigation_run_length_us) {
        if (!settings_rules::is_valid_irrigation_run_length(irrigation_run_length_us)) {
            return false;
        }
        irrigation_run_length_us_ = irrigation_run_length_us;
        return true;
    }

    [[nodiscard]] bool set_irrigation_wait_time(std::int64_t irrigation_wait_time_us) {
        if (!settings_rules::is_valid_irrigation_wait_time(irrigation_wait_time_us)) {
            return false;
        }
        irrigation_wait_time_us_ = irrigation_wait_time_us;
        return true;
    }

    // Either value is valid, which leaves nothing to refuse.
    void set_automatic_irrigation(bool automatic_irrigation) {
        automatic_irrigation_ = automatic_irrigation;
    }

    [[nodiscard]] bool set_quiet_window(const QuietWindow& quiet_window) {
        if (!settings_rules::is_valid_quiet_window(quiet_window)) {
            return false;
        }
        quiet_window_ = quiet_window;
        return true;
    }

    float moisture_target() const {
        return moisture_target_;
    }

    float moisture_deadband() const {
        return moisture_deadband_;
    }

    SensorCalibration sensor_calibration() const {
        return sensor_calibration_;
    }

    std::int64_t irrigation_run_length() const {
        return irrigation_run_length_us_;
    }

    std::int64_t irrigation_wait_time() const {
        return irrigation_wait_time_us_;
    }

    bool automatic_irrigation() const {
        return automatic_irrigation_;
    }

    QuietWindow quiet_window() const {
        return quiet_window_;
    }

    // Every value in use, in the shape the class is seeded from
    Config config() const {
        return {
            .moisture_target = moisture_target_,
            .moisture_deadband = moisture_deadband_,
            .sensor_calibration = sensor_calibration_,
            .irrigation_run_length_us = irrigation_run_length_us_,
            .irrigation_wait_time_us = irrigation_wait_time_us_,
            .automatic_irrigation = automatic_irrigation_,
            .quiet_window = quiet_window_,
        };
    }

private:
    float moisture_target_{0.0f};
    float moisture_deadband_{0.0f};
    SensorCalibration sensor_calibration_{};
    std::int64_t irrigation_run_length_us_{0};
    std::int64_t irrigation_wait_time_us_{0};
    bool automatic_irrigation_{false};
    QuietWindow quiet_window_{};
};
