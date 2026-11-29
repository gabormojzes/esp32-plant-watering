#pragma once

#include <cstdint>

#include "irrigation_controller.hpp"
#include "messaging/command.hpp"
#include "runtime_settings.hpp"

// Converts each field a received command carries to its units and validates it,
// then puts the settings in use and hands a pump request to the irrigation
// controller. Shared by every transport and format.
class CommandHandler {
public:
    CommandHandler(RuntimeSettings& runtime_settings, IrrigationController& irrigation_controller);
    // Returns true when at least one setting changed. A field carrying the value
    // already in use applies but changes nothing. A payload with any field that
    // fails, or with half a pair, changes nothing and asks the pump for nothing.
    [[nodiscard]] bool handle(const Command& command, std::int64_t now_us);

private:
    RuntimeSettings& runtime_settings_;
    IrrigationController& irrigation_controller_;
};
