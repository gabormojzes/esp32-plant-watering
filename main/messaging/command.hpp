#pragma once

#include <optional>

// One received command as sent. A field is set only when the payload carried
// it, and holds the value as sent, unconverted and unvalidated: a number in
// seconds, percent or raw counts, or a flag.
struct Command {
    struct Sensor {
        struct Calibration {
            std::optional<double> adc_min;
            std::optional<double> adc_max;
        };

        Calibration calibration{};
    };

    struct Irrigation {
        std::optional<double> moisture_target;
        std::optional<double> moisture_deadband;
        std::optional<bool> automatic;
        std::optional<double> run_length_s;
        std::optional<double> wait_time_s;
    };

    struct Pump {
        std::optional<bool> run;
        std::optional<bool> stop;
    };

    struct Time {
        std::optional<double> local_s;
    };

    struct Device {
        Time time{};
    };

    Sensor sensor{};
    Irrigation irrigation{};
    Pump pump{};
    Device device{};
};
