#pragma once

#include <cstdint>
#include <optional>

#include "irrigation_controller.hpp"
#include "messaging/command.hpp"
#include "pump_request.hpp"
#include "runtime_settings.hpp"

// Converts each setting a received command carries to its units, validates it,
// and applies it to RuntimeSettings, then hands a pump request to the irrigation
// controller. Shared by every transport and format.
class CommandHandler {
public:
    CommandHandler(RuntimeSettings& runtime_settings, IrrigationController& irrigation_controller);
    // Returns true when at least one setting changed. A field carrying the value
    // already in use applies but changes nothing.
    [[nodiscard]] bool handle(const Command& command, std::int64_t now_us);

private:
    // A stop outranks a run carried alongside it, which leaves the pump off when
    // the two disagree.
    static std::optional<PumpRequest> pump_request(const Command& command);
    void apply_moisture_band(const Command::Irrigation& irrigation);
    void apply_sensor_calibration(const Command::Sensor::Calibration& calibration);
    void apply_irrigation_run_length(std::optional<double> irrigation_run_length_s);
    void apply_irrigation_wait_time(std::optional<double> irrigation_wait_time_s);
    void apply_automatic_irrigation(std::optional<bool> automatic_irrigation);

    RuntimeSettings& runtime_settings_;
    IrrigationController& irrigation_controller_;
};
