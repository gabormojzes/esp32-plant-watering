#include "command_handler.hpp"

#include <esp_log.h>

#include <cstdint>
#include <optional>

#include "hardware/adc_range.hpp"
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

}  // namespace

CommandHandler::CommandHandler(
    RuntimeSettings& runtime_settings, IrrigationController& irrigation_controller
)
    : runtime_settings_{runtime_settings}, irrigation_controller_{irrigation_controller} {}

bool CommandHandler::handle(const Command& command, std::int64_t now_us) {
    const RuntimeSettings::Config before{runtime_settings_.config()};
    apply_moisture_band(command.irrigation);
    apply_sensor_calibration(command.sensor.calibration);
    apply_irrigation_run_length(command.irrigation.run_length_s);
    apply_irrigation_wait_time(command.irrigation.wait_time_s);
    apply_automatic_irrigation(command.irrigation.automatic);

    // The settings apply first, which gives a run in the same command its new run length
    if (const std::optional<PumpRequest> request{pump_request(command)}) {
        irrigation_controller_.request(*request, now_us);
    }
    return runtime_settings_.config() != before;
}

std::optional<PumpRequest> CommandHandler::pump_request(const Command& command) {
    if (command.pump.stop.value_or(false)) {
        ESP_LOGI(TAG, "pump.stop requested");
        return PumpRequest::Stop;
    }
    if (command.pump.run.value_or(false)) {
        ESP_LOGI(TAG, "pump.run requested");
        return PumpRequest::Run;
    }
    return std::nullopt;
}

// Target and deadband are judged as one band, and an invalid value drops both. A
// command carrying only one fills the other from the setting in use.
void CommandHandler::apply_moisture_band(const Command::Irrigation& irrigation) {
    if (!irrigation.moisture_target && !irrigation.moisture_deadband) {
        return;
    }

    std::optional<float> target{};
    if (irrigation.moisture_target) {
        target = settable_percent(*irrigation.moisture_target);
        if (!target) {
            return;
        }
    }
    std::optional<float> deadband{};
    if (irrigation.moisture_deadband) {
        deadband = settable_percent(*irrigation.moisture_deadband);
        if (!deadband) {
            return;
        }
    }

    const float moisture_target{target.value_or(runtime_settings_.moisture_target())};
    const float moisture_deadband{deadband.value_or(runtime_settings_.moisture_deadband())};
    if (!runtime_settings_.set_moisture_band(moisture_target, moisture_deadband)) {
        ESP_LOGW(
            TAG,
            "irrigation.moistureDeadband must be at least %g, and irrigation.moistureTarget +/- "
            "moistureDeadband within 0..100",
            settings_rules::MIN_MOISTURE_DEADBAND
        );
        return;
    }
    ESP_LOGI(
        TAG,
        "irrigation.moistureTarget -> %.2f, irrigation.moistureDeadband -> %.2f",
        moisture_target,
        moisture_deadband
    );
}

// The two ends are judged as one pair, and an invalid value drops both. A command
// carrying only one fills the other from the setting in use.
void CommandHandler::apply_sensor_calibration(const Command::Sensor::Calibration& calibration) {
    if (!calibration.adc_min && !calibration.adc_max) {
        return;
    }

    std::optional<std::uint16_t> adc_min{};
    if (calibration.adc_min) {
        adc_min = settable_count(*calibration.adc_min);
        if (!adc_min) {
            return;
        }
    }
    std::optional<std::uint16_t> adc_max{};
    if (calibration.adc_max) {
        adc_max = settable_count(*calibration.adc_max);
        if (!adc_max) {
            return;
        }
    }

    const SensorCalibration in_use{runtime_settings_.sensor_calibration()};
    const SensorCalibration sensor_calibration{
        .adc_min = adc_min.value_or(in_use.adc_min),
        .adc_max = adc_max.value_or(in_use.adc_max),
    };
    if (!runtime_settings_.set_sensor_calibration(sensor_calibration)) {
        ESP_LOGW(
            TAG,
            "sensor.calibration.adcMin must be below adcMax, and adcMax at most %u",
            static_cast<unsigned>(adc_range::MAX_RAW)
        );
        return;
    }
    ESP_LOGI(
        TAG,
        "sensor.calibration.adcMin -> %u, sensor.calibration.adcMax -> %u",
        static_cast<unsigned>(sensor_calibration.adc_min),
        static_cast<unsigned>(sensor_calibration.adc_max)
    );
}

// Whole seconds only. A fractional value is ignored rather than truncated into a
// setting nobody sent.
void CommandHandler::apply_irrigation_run_length(std::optional<double> irrigation_run_length_s) {
    if (!irrigation_run_length_s) {
        return;
    }
    const std::optional<std::int64_t> irrigation_run_length_us{
        time_utils::whole_seconds_to_us(*irrigation_run_length_s)
    };
    if (!irrigation_run_length_us ||
        !runtime_settings_.set_irrigation_run_length(*irrigation_run_length_us)) {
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
        return;
    }
    ESP_LOGI(
        TAG,
        "irrigation.runLength -> %lld s",
        static_cast<long long>(time_utils::to_seconds_floor(*irrigation_run_length_us))
    );
}

void CommandHandler::apply_irrigation_wait_time(std::optional<double> irrigation_wait_time_s) {
    if (!irrigation_wait_time_s) {
        return;
    }
    const std::optional<std::int64_t> irrigation_wait_time_us{
        time_utils::whole_seconds_to_us(*irrigation_wait_time_s)
    };
    if (!irrigation_wait_time_us ||
        !runtime_settings_.set_irrigation_wait_time(*irrigation_wait_time_us)) {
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
        return;
    }
    ESP_LOGI(
        TAG,
        "irrigation.waitTime -> %lld s",
        static_cast<long long>(time_utils::to_seconds_floor(*irrigation_wait_time_us))
    );
}

void CommandHandler::apply_automatic_irrigation(std::optional<bool> automatic_irrigation) {
    if (!automatic_irrigation) {
        return;
    }
    runtime_settings_.set_automatic_irrigation(*automatic_irrigation);
    ESP_LOGI(TAG, "irrigation.automatic -> %s", *automatic_irrigation ? "true" : "false");
}
