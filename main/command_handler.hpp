#pragma once

#include <cstdint>

#include "irrigation_controller.hpp"
#include "messaging/command.hpp"
#include "runtime_settings.hpp"
#include "time/time_manager.hpp"

// Converts each field a received command carries to its units and validates it,
// then puts the settings in use, sets the time and hands a pump request to the
// irrigation controller. Shared by every transport and format.
class CommandHandler {
public:
    CommandHandler(
        RuntimeSettings& runtime_settings,
        IrrigationController& irrigation_controller,
        TimeManager& time_manager
    );
    // Returns true when at least one setting changed. A field carrying the value
    // already in use applies but changes nothing. A payload with any field that
    // fails, or with half a pair, changes nothing, leaves the time as it is and asks
    // the pump for nothing.
    [[nodiscard]] bool handle(const Command& command, std::int64_t now_us);

private:
    RuntimeSettings& runtime_settings_;
    IrrigationController& irrigation_controller_;
    TimeManager& time_manager_;
};
