#include <driver/gpio.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <tuple>

#include "command_handler.hpp"
#include "fake_system_time.hpp"
#include "hardware/gpio_output.hpp"
#include "hardware/pump.hpp"
#include "irrigation_controller.hpp"
#include "irrigation_policy.hpp"
#include "messaging/command.hpp"
#include "messaging/json_codec.hpp"
#include "messaging/payload.hpp"
#include "runtime_settings.hpp"
#include "settings_rules.hpp"
#include "shared/constants.hpp"
#include "shared/time_utils.hpp"
#include "time/time_info.hpp"
#include "time/time_manager.hpp"

using constants::US_PER_MS;
using constants::US_PER_S;

// Decodes whatever a transport could deliver and applies what passes the
// checks. The settings must stay within their bounds whatever arrives.
// libFuzzer calls the entry point by this name.
// NOLINTNEXTLINE(readability-identifier-naming)
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    // A transport refuses anything longer before it reaches the codec.
    if (size > Payload::BUFFER_SIZE) {
        return -1;
    }
    Payload payload{};
    payload.length = static_cast<int>(size);
    std::copy_n(data, size, payload.data.begin());

    const std::optional<Command> command{json_codec::decode_command(payload)};
    if (!command) {
        return 0;
    }

    RuntimeSettings runtime_settings{RuntimeSettings::Config{
        .moisture_target = 50.0f,
        .moisture_deadband = 5.0f,
        .sensor_calibration = {.adc_min = 1000, .adc_max = 3000},
        .irrigation_run_length_us = 5 * US_PER_S,
        .irrigation_wait_time_us = 60 * US_PER_S,
        .automatic_irrigation = true,
        .quiet_window = {.enabled = false, .start_s = 79200, .end_s = 21600},
    }};
    GpioOutput gpio_output{GpioOutput::Config{.pin = GPIO_NUM_22, .settle_time_us = 1 * US_PER_MS}};
    Pump pump{gpio_output};
    pump.init();
    fake_system_time::now_us = 0;
    TimeManager time_manager{{.zone = "UTC", .rule = {}}, {}};
    const IrrigationPolicy irrigation_policy{
        runtime_settings,
        time_manager,
        IrrigationPolicy::Config{.max_reading_age_us = 60 * US_PER_S}
    };
    IrrigationController irrigation_controller{
        pump,
        irrigation_policy,
        runtime_settings,
        IrrigationController::Config{.boot_lockout_us = 0}
    };
    CommandHandler handler{runtime_settings, irrigation_controller, time_manager};
    std::ignore = handler.handle(*command, 0);

    const bool in_bounds{
        settings_rules::is_valid_moisture_band(
            runtime_settings.moisture_target(), runtime_settings.moisture_deadband()
        ) &&
        settings_rules::is_valid_sensor_calibration(runtime_settings.sensor_calibration()) &&
        settings_rules::is_valid_irrigation_run_length(runtime_settings.irrigation_run_length()) &&
        settings_rules::is_valid_irrigation_wait_time(runtime_settings.irrigation_wait_time()) &&
        settings_rules::is_valid_quiet_window(runtime_settings.quiet_window())
    };
    const std::optional<std::int64_t> local_time_s{time_manager.info().local_s};
    const bool time_in_span{
        !local_time_s ||
        (*local_time_s >= time_utils::MIN_TIME_S && *local_time_s <= time_utils::MAX_TIME_S)
    };
    if (!in_bounds || !time_in_span) {
        std::abort();
    }
    return 0;
}
