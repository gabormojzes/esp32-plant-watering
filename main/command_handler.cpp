#include "command_handler.hpp"

#include <esp_log.h>

#include <cstdint>
#include <optional>

#include "hardware/adc_range.hpp"
#include "pump_request.hpp"
#include "quiet_window.hpp"
#include "settings_rules.hpp"
#include "shared/math_utils.hpp"
#include "shared/time_utils.hpp"

namespace {

constexpr char TAG[]{"COMMAND_HANDLER"};

// Returns the percent a received number sets, or nullopt outside 0..100.
// Rounded to a tenth first, which leaves the rule to judge the value that would
// run. The rule also refuses NaN and infinity.
std::optional<float> settable_percent(double value) {
    const double tenth{math_utils::nearest_tenth(value)};
    if (!settings_rules::is_valid_percent(tenth)) {
        ESP_LOGW(TAG, "%g is not a percent within 0..100", value);
        return std::nullopt;
    }
    return static_cast<float>(tenth);
}

// Returns the raw count a received number sets, or nullopt unless it is a whole
// number a count can hold. A fraction is refused rather than rounded into a count
// nobody read.
std::optional<std::uint16_t> settable_count(double value) {
    const std::optional<std::uint16_t> count{math_utils::whole_count<std::uint16_t>(value)};
    if (!count) {
        ESP_LOGW(TAG, "%g is not a whole raw count", value);
    }
    return count;
}

std::optional<std::int64_t> settable_time_of_day(
    const time_utils::TimeOfDayText& text, const char* field
) {
    const std::optional<std::int64_t> seconds{time_utils::parse_time_of_day(text.data())};
    if (!seconds) {
        ESP_LOGW(TAG, "%s is not HH:MM", field);
    }
    return seconds;
}

bool whole_or_absent(bool has_first, bool has_second, const char* first, const char* second) {
    if (has_first != has_second) {
        ESP_LOGW(TAG, "%s and %s must be sent together", first, second);
        return false;
    }
    return true;
}

bool apply_moisture_band(const Command::Irrigation& irrigation, RuntimeSettings& runtime_settings) {
    if (!whole_or_absent(
            irrigation.moisture_target.has_value(),
            irrigation.moisture_deadband.has_value(),
            "irrigation.moistureTarget",
            "irrigation.moistureDeadband"
        )) {
        return false;
    }
    if (!irrigation.moisture_target || !irrigation.moisture_deadband) {
        return true;
    }

    const std::optional<float> target{settable_percent(*irrigation.moisture_target)};
    const std::optional<float> deadband{settable_percent(*irrigation.moisture_deadband)};
    if (!target || !deadband) {
        return false;
    }
    if (!runtime_settings.set_moisture_band(*target, *deadband)) {
        ESP_LOGW(
            TAG,
            "irrigation.moistureDeadband must be at least %g, and irrigation.moistureTarget +/- "
            "deadband within 0..100",
            settings_rules::MIN_MOISTURE_DEADBAND
        );
        return false;
    }
    return true;
}

bool apply_sensor_calibration(
    const Command::Sensor::Calibration& calibration, RuntimeSettings& runtime_settings
) {
    if (!whole_or_absent(
            calibration.adc_min.has_value(),
            calibration.adc_max.has_value(),
            "sensor.calibration.adcMin",
            "sensor.calibration.adcMax"
        )) {
        return false;
    }
    if (!calibration.adc_min || !calibration.adc_max) {
        return true;
    }

    const std::optional<std::uint16_t> adc_min{settable_count(*calibration.adc_min)};
    const std::optional<std::uint16_t> adc_max{settable_count(*calibration.adc_max)};
    if (!adc_min || !adc_max) {
        return false;
    }
    if (!runtime_settings.set_sensor_calibration({.adc_min = *adc_min, .adc_max = *adc_max})) {
        ESP_LOGW(
            TAG,
            "sensor.calibration.adcMin must be below adcMax, and adcMax at most %u",
            static_cast<unsigned>(adc_range::MAX_RAW)
        );
        return false;
    }
    return true;
}

// Whole seconds only. A fractional value is refused rather than truncated into a
// setting nobody sent.
bool apply_irrigation_run_length(
    std::optional<double> irrigation_run_length_s, RuntimeSettings& runtime_settings
) {
    if (!irrigation_run_length_s) {
        return true;
    }
    const std::optional<std::int64_t> irrigation_run_length_us{
        time_utils::whole_seconds_to_us(*irrigation_run_length_s)
    };
    if (!irrigation_run_length_us ||
        !runtime_settings.set_irrigation_run_length(*irrigation_run_length_us)) {
        // Quoted in whole seconds. Rounding the lower bound up and the upper down
        // gives exactly the whole-second values the setter accepts.
        ESP_LOGW(
            TAG,
            "irrigation.runLength must be whole seconds within %lld..%lld",
            static_cast<long long>(
                time_utils::to_seconds_ceil(settings_rules::MIN_IRRIGATION_RUN_LENGTH_US)
            ),
            static_cast<long long>(
                time_utils::to_seconds_floor(settings_rules::MAX_IRRIGATION_RUN_LENGTH_US)
            )
        );
        return false;
    }
    return true;
}

bool apply_irrigation_wait_time(
    std::optional<double> irrigation_wait_time_s, RuntimeSettings& runtime_settings
) {
    if (!irrigation_wait_time_s) {
        return true;
    }
    const std::optional<std::int64_t> irrigation_wait_time_us{
        time_utils::whole_seconds_to_us(*irrigation_wait_time_s)
    };
    if (!irrigation_wait_time_us ||
        !runtime_settings.set_irrigation_wait_time(*irrigation_wait_time_us)) {
        // Quoted in whole seconds. Rounding the lower bound up and the upper down
        // gives exactly the whole-second values the setter accepts.
        ESP_LOGW(
            TAG,
            "irrigation.waitTime must be whole seconds within %lld..%lld",
            static_cast<long long>(
                time_utils::to_seconds_ceil(settings_rules::MIN_IRRIGATION_WAIT_TIME_US)
            ),
            static_cast<long long>(
                time_utils::to_seconds_floor(settings_rules::MAX_IRRIGATION_WAIT_TIME_US)
            )
        );
        return false;
    }
    return true;
}

bool apply_automatic_irrigation(
    std::optional<bool> automatic_irrigation, RuntimeSettings& runtime_settings
) {
    if (automatic_irrigation) {
        runtime_settings.set_automatic_irrigation(*automatic_irrigation);
    }
    return true;
}

bool apply_quiet_window(
    const Command::QuietWindow& quiet_window, RuntimeSettings& runtime_settings
) {
    if (!whole_or_absent(
            quiet_window.start.has_value(),
            quiet_window.end.has_value(),
            "irrigation.quietWindow.start",
            "irrigation.quietWindow.end"
        )) {
        return false;
    }
    if (!quiet_window.enabled && !quiet_window.start) {
        return true;
    }

    QuietWindow window{runtime_settings.quiet_window()};
    window.enabled = quiet_window.enabled.value_or(window.enabled);
    if (quiet_window.start && quiet_window.end) {
        const std::optional<std::int64_t> start_s{
            settable_time_of_day(*quiet_window.start, "irrigation.quietWindow.start")
        };
        const std::optional<std::int64_t> end_s{
            settable_time_of_day(*quiet_window.end, "irrigation.quietWindow.end")
        };
        if (!start_s || !end_s) {
            return false;
        }
        window.start_s = *start_s;
        window.end_s = *end_s;
    }
    if (!runtime_settings.set_quiet_window(window)) {
        ESP_LOGW(TAG, "irrigation.quietWindow.start and irrigation.quietWindow.end must differ");
        return false;
    }
    return true;
}

// Takes whole seconds within the span that the device's zone can set, which
// refuses a local time its clock skips.
bool take_local_time(
    std::optional<double> sent_local_s,
    const TimeManager& time_manager,
    std::optional<std::int64_t>& local_time_s
) {
    if (!sent_local_s) {
        return true;
    }
    const std::optional<std::uint64_t> whole_s{
        math_utils::whole_count<std::uint64_t>(*sent_local_s)
    };
    if (!whole_s || *whole_s > static_cast<std::uint64_t>(time_utils::MAX_TIME_S)) {
        ESP_LOGW(
            TAG,
            "device.time.local must be whole seconds within %lld..%lld",
            static_cast<long long>(time_utils::MIN_TIME_S),
            static_cast<long long>(time_utils::MAX_TIME_S)
        );
        return false;
    }
    if (!time_manager.accepts_local(static_cast<std::int64_t>(*whole_s))) {
        return false;
    }
    local_time_s = static_cast<std::int64_t>(*whole_s);
    return true;
}

// A stop outranks a run carried alongside it, which leaves the pump off when the
// two disagree. A flag carried as false asks for nothing.
std::optional<PumpRequest> pump_request(const Command::Pump& pump) {
    if (pump.stop.value_or(false)) {
        return PumpRequest::Stop;
    }
    if (pump.run.value_or(false)) {
        return PumpRequest::Run;
    }
    return std::nullopt;
}

}  // namespace

CommandHandler::CommandHandler(
    RuntimeSettings& runtime_settings,
    IrrigationController& irrigation_controller,
    TimeManager& time_manager
)
    : runtime_settings_{runtime_settings},
      irrigation_controller_{irrigation_controller},
      time_manager_{time_manager} {}

bool CommandHandler::handle(const Command& command, std::int64_t now_us) {
    RuntimeSettings candidate{runtime_settings_.config()};
    std::optional<std::int64_t> local_time_s{};
    const bool valid{
        apply_moisture_band(command.irrigation, candidate) &&
        apply_sensor_calibration(command.sensor.calibration, candidate) &&
        apply_irrigation_run_length(command.irrigation.run_length_s, candidate) &&
        apply_irrigation_wait_time(command.irrigation.wait_time_s, candidate) &&
        apply_automatic_irrigation(command.irrigation.automatic, candidate) &&
        apply_quiet_window(command.irrigation.quiet_window, candidate) &&
        take_local_time(command.device.time.local_s, time_manager_, local_time_s)
    };
    if (!valid) {
        return false;
    }

    const RuntimeSettings::Config settings{candidate.config()};
    const bool changed{settings != runtime_settings_.config()};
    if (changed) {
        runtime_settings_ = candidate;
        ESP_LOGI(
            TAG,
            "Settings -> moistureTarget %.1f, moistureDeadband %.1f, adcMin %u, adcMax %u, "
            "runLength %lld s, waitTime %lld s, automatic %s, quietWindow.enabled %s %s-%s",
            settings.moisture_target,
            settings.moisture_deadband,
            static_cast<unsigned>(settings.sensor_calibration.adc_min),
            static_cast<unsigned>(settings.sensor_calibration.adc_max),
            static_cast<long long>(time_utils::to_seconds_floor(settings.irrigation_run_length_us)),
            static_cast<long long>(time_utils::to_seconds_floor(settings.irrigation_wait_time_us)),
            settings.automatic_irrigation ? "true" : "false",
            settings.quiet_window.enabled ? "true" : "false",
            time_utils::format_time_of_day(settings.quiet_window.start_s).data(),
            time_utils::format_time_of_day(settings.quiet_window.end_s).data()
        );
    }

    if (local_time_s) {
        time_manager_.set_local(*local_time_s);
    }

    // The settings apply first, which gives a run in the same command its new run length
    if (const std::optional<PumpRequest> request{pump_request(command.pump)}) {
        irrigation_controller_.request(*request, now_us);
    }
    return changed;
}
